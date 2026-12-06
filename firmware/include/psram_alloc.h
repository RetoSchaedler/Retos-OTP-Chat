#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void *psram_malloc(size_t size);
void psram_free(void *ptr);
void *psram_realloc(void *ptr, size_t size);
uint32_t lv_millis(void);

#ifdef __cplusplus
}
#endif
