#ifndef KERNELS_H
#define KERNELS_H

#include <stddef.h>
#include <stdint.h>

#define MAT_N 16

uint32_t k_crc32(const uint8_t *data, size_t len);
void     k_matmul(const float *a, const float *b, float *c);
void     k_sort(uint32_t *a, size_t len);

#endif
