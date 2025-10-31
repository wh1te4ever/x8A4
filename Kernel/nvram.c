//
// Created by cryptic on 12/19/24.
//

/**
 * @file nvram.c
 * @author Cryptiiiic
 * @brief This file is for all kernel nvram related code.
 * @version 1.0.1
 * @date 2024-12-19
 *
 * @copyright Copyright (c) 2024
 */

/* Include headers */
#include <libkrw.h>
#include <x8A4/Kernel/kernel.h>
#include <x8A4/Kernel/offsets.h>
#include <x8A4/Kernel/nvram.h>
#include <x8A4/Kernel/osobject.h>
#include <x8A4/Logger/logger.h>
#include <x8A4/x8A4.h>

/* Cached Variables */
struct nvram_key *nvram_keys_cached;
int nvram_keys_count_cached = -1;

/* Functions */
/**
 * @brief           Gets a service's nvram dict from it's kobject
 * @param[in]       service
 * @return          Address of the nvram dict
 */
uint64_t get_service_nvram_dict(io_service_t service) {
  uint64_t kobject = get_ipc_kobject(service);
  if (!kobject) {
    x8A4_log_error("Kobject is NULL!\n", "");
    return 0;
  }

  uint64_t what = 0;
  // (lldb) p/x offsetof(IODTNVRAM, _format)
  // (unsigned long) 0x0000000000000098
  kread(kobject+0x98, &what, 8);
  // printf("what(kobject + 0x98) = 0x%llx\n", what);

  // (lldb) p/x offsetof(IONVRAMCHRPHandler, _varDict)
  // (unsigned long) 0x0000000000000048
  kread(what+0x48, &what, 8);
  // printf("what+0x48 = 0x%llx\n", what);
  
#if 0
  // Some trace for figure out ...
  // __ZN9IODTNVRAM10getVarDictER11OSSharedPtrI12OSDictionaryE IODTNVRAM::getVarDict
  uint64_t what = 0;
  kread(kobject + 0x98, &what, 8);
  printf("what(kobject + 0x98) = 0x%llx\n", what);  //__ZN9IODTNVRAM10getVarDictER11OSSharedPtrI12OSDictionaryE

  kread(what, &what, 8);
  printf("what(what) = 0x%llx\n", what);

  kread(what+0x70, &what, 8);
  printf("what+0x70 = 0x%llx\n", what);

  khexdump2(what, 0x1000); //IONVRAMCHRPHandler::getVarDict 0xFFFFFFF0078A2578 opcode
  exit(1);
#endif

  int ret = 0;
  uint64_t nvram_dict = what;

  if (ret || !nvram_dict) {
    x8A4_log_error("Failed to read kernel nvram dict from kobject! (%d: 0x%016llX)\n", ret, nvram_dict);
    return 0;
  }
  return nvram_dict;
}

/**
 * @brief           Find key name in key name cache
 * @param[in]       key
 * @param[in]       type
 * @return          Name of the key
 */
const char *find_nvram_key(const char *key, enum nvram_key_type type) {
  if(!key || (strlen(key) == 0)) {
    return NULL;
  }
  if(!nvram_keys_cached) {
    return NULL;
  }
  for(int i = 0; i < nvram_keys_count_cached; i++) {
    if(nvram_keys_cached[i].type != type) {
      continue;
    }
    if(strlen(key) != strlen(nvram_keys_cached[i].key_original)) {
      continue;
    }
    if(strcmp(nvram_keys_cached[i].key_original, key) == 0 && strstr(nvram_keys_cached[i].key, key)) {
      return nvram_keys_cached[i].key;
    }
  }
  return NULL;
}

/**
 * @brief           Setup key name cache and get key name for type
 * @param[in]       key
 * @param[in]       type
 * @return          Name of the key
 */
const char *get_nvram_key(const char *key, enum nvram_key_type type) {
  if(!key || (strlen(key) == 0)) {
    return NULL;
  }
  if(!nvram_keys_cached || nvram_keys_count_cached == -1) {
    nvram_keys_cached = (struct nvram_key *)calloc(NVRAM_KEY_LIMIT, sizeof(struct nvram_key));
    nvram_keys_count_cached = 0;
  }
  if(!nvram_keys_cached) {
    x8A4_log_error("Failed to calloc memory for nvram keys!\n", "");
    return NULL;
  }
  const char *key_cached = find_nvram_key(key, type);
  if(key_cached) {
    return key_cached;
  }
  nvram_keys_cached[nvram_keys_count_cached].key_original = (char *)key;
  nvram_keys_cached[nvram_keys_count_cached].type = type;
  switch (type) {
    case KEY_NORMAL:
      nvram_keys_cached[nvram_keys_count_cached].key = (char *)key;
      gc_d_cached[gc_d_count_cached++] = (uint64_t)key;
      break;
    case KEY_SYSTEM:
      nvram_keys_cached[nvram_keys_count_cached].key = (char *)calloc(1, 100);
      snprintf(nvram_keys_cached[nvram_keys_count_cached].key, 100, "%s%s", kAppleSystemVarGUID, (char *)key);
      break;
    case KEY_NVRAM:
      nvram_keys_cached[nvram_keys_count_cached].key = (char *)calloc(1, 100);
      snprintf(nvram_keys_cached[nvram_keys_count_cached].key, 100, "%s%s", kAppleNVRAMGUID, (char *)key);
      break;
  }
  return nvram_keys_cached[nvram_keys_count_cached++].key;
}

/**
 * @brief           Get nvram entry bytes from matching key
 * @param[in]       nvram_dict
 * @param[in]       key
 * @param[in]       type
 * @param[out]      out_size
 * @return          Pointer to the nvram entry bytes
 */
uint8_t *get_nvram_entry_bytes(uint64_t nvram_dict, const char *key, enum os_type type,
                               uint32_t *out_size) {
  if (!out_size) {
    x8A4_log_error("Failed to continue with getting entry bytes, out_size is "
            "NULL!\n", "");
    return NULL;
  }
  uint64_t entry_addr = 0;
  for(int i = 0; i < 3; i++) {
    entry_addr = 0;
    const char *key_tmp = get_nvram_key(key, i);
    entry_addr = get_entry_from_os_dict(nvram_dict, type, key_tmp, out_size);
    if(entry_addr) {
      break;
    }
  }
  if (!entry_addr) {
    x8A4_log_error("Failed to get entry address from nvram dict!\n", "");
    return NULL;
  }
  if (!*out_size) {
    x8A4_log_error("Failed to entry size from nvram dict!\n", "");
    return NULL;
  }
  if(verbose_cached) {
    x8A4_log_debug("entry_addr: 0x%016llX\n", entry_addr);
    x8A4_log_debug("out_size: 0x%016llX\n",(uint64_t)out_size);
    x8A4_log_debug("out_size: 0x%08X\n", *out_size);
  }
  uint8_t *entry_bytes = (uint8_t *)calloc(1, *out_size + 1);
  int ret = kread(entry_addr, entry_bytes, *out_size);
  if (ret) {
    if (entry_bytes)
      free(entry_bytes);
    x8A4_log_error("Failed to read entry bytes from nvram dict! (%d:%s)\n", ret, strerror(ret));
    return NULL;
  }
  gc_cached[gc_count_cached++] = (uint64_t)entry_bytes;
  x8A4_log_debug_error("gc_cached[gc_count_cached++]: %d val: 0x%016llX\n", __LINE__, entry_bytes);
  return entry_bytes;
}

/**
 * @brief           Set nvram entry bytes for matching key
 * @param[in]       nvram_dict
 * @param[in]       key
 * @param[in]       entry_bytes
 * @param[in]       size
 * @param[in]       type
 * @return          Pointer to the modified nvram entry bytes
 */
int set_nvram_entry_bytes(uint64_t nvram_dict, const char *key,
                          uint8_t *entry_bytes, uint32_t size, enum os_type type) {
  x8A4_log_debug("key: %s bytes: 0x%llX\n", key, (uint64_t)entry_bytes);
  if(key && strstr(key, kBootNoncePropertyKey) == 0) {
    x8A4_log("WARNING! YOU ARE CALLING SET NVRAM FUNCTION THIS IS "
                   "DANGEROUS AND COULD BOOTLOOP!\n",
                   "");
    x8A4_log("Enter) Exit\n", "");
    x8A4_log("1) Continue\n", "");
    char msg[100];
    if (fgets(msg, sizeof msg, stdin)) {
      if (strcmp(msg, "1\n") != 0) {
        return -1;
      }
    }
  }
  x8A4_log_debug("Setting nvram entry(%s) bytes(%p:%u) type(%d)\n", key, entry_bytes, size, type);
  uint64_t entry_addr = 0;
  for(int i = 0; i < 3; i++) {
    const char *key_tmp = get_nvram_key(key, i);
    entry_addr = get_entry_from_os_dict(nvram_dict, type, key_tmp, NULL);
    if(entry_addr) {
      break;
    }
  }
  if (!entry_addr) {
    x8A4_log_error("Failed to set nvram bytes, entry %s missing from nvram!\n", key);
    return -1;
  }
  uint64_t read_test = 0;
  int ret = kread(entry_addr, &read_test, 8);
  if (ret) {
    x8A4_log_error("!kread (%d)\n", ret);
    return -1;
  }
  ret = kwrite(entry_bytes, entry_addr, size);
  if (ret) {
    x8A4_log_error("!kwrite (%d)\n", ret);
    return -1;
  }
  return 0;
}
