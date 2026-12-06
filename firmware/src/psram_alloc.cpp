#include "psram_alloc.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <stdlib.h>

extern "C" void *psram_malloc(size_t size) {
  if (size == 0) {
    return nullptr;
  }
  void *ptr = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (ptr == nullptr) {
    ptr = malloc(size);
  }
  return ptr;
}

extern "C" void psram_free(void *ptr) {
  free(ptr);
}

extern "C" void *psram_realloc(void *ptr, size_t size) {
  if (ptr == nullptr) {
    return psram_malloc(size);
  }
  if (size == 0) {
    free(ptr);
    return nullptr;
  }
  return realloc(ptr, size);
}

extern "C" uint32_t lv_millis(void) {
  return millis();
}
