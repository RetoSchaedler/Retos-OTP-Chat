#include <stddef.h>
#include <stdlib.h>

#include <esp_heap_caps.h>

extern "C" {

void *codec2_malloc(size_t size) {
  void *ptr = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (ptr == nullptr) {
    ptr = malloc(size);
  }
  return ptr;
}

void *codec2_calloc(size_t nmemb, size_t size) {
  void *ptr = heap_caps_calloc(nmemb, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (ptr == nullptr) {
    ptr = calloc(nmemb, size);
  }
  return ptr;
}

void codec2_free(void *ptr) {
  if (ptr != nullptr) {
    heap_caps_free(ptr);
  }
}

}
