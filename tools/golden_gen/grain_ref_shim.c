#include <stddef.h>
#include <string.h>
void svt_memcpy_c(void *dst_ptr, void const *src_ptr, size_t size) { memcpy(dst_ptr, src_ptr, size); }
void (*svt_memcpy)(void *, void const *, size_t) = svt_memcpy_c;
void svt_aom_log(int level, const char* tag, const char* format, ...) { (void)level; (void)tag; (void)format; }

