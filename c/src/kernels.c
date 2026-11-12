/* The three benchmark kernels: the same algorithms as rust/src/kernels.rs.
 *
 * noipa = "no inter-procedural optimisation": the kernel is never inlined AND the
 * compiler may not make a specialised copy for the constant length it sees in
 * main() (GCC otherwise creates e.g. k_sort.constprop.0 with the length baked in,
 * which would be an unfair advantage). `used` keeps the symbol alive.
 * The names k_crc32 / k_matmul / k_sort match the Rust symbols exactly,
 * so report.py can compare their code size.
 */
#include "kernels.h"

/* Bitwise CRC-32 (no lookup table): integer / shift / xor work. */
__attribute__((noipa, used))
uint32_t k_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

/* c = a * b for 16x16 float matrices. The Makefile passes -ffp-contract=off
 * so the compiler does not fuse multiply+add into one FMA instruction,
 * because Rust never does that on its own. */
__attribute__((noipa, used))
void k_matmul(const float *a, const float *b, float *c)
{
    for (int i = 0; i < MAT_N; i++) {
        for (int j = 0; j < MAT_N; j++) {
            float acc = 0.0f;
            for (int k = 0; k < MAT_N; k++) {
                acc += a[i * MAT_N + k] * b[k * MAT_N + j];
            }
            c[i * MAT_N + j] = acc;
        }
    }
}

/* In-place insertion sort. */
__attribute__((noipa, used))
void k_sort(uint32_t *a, size_t len)
{
    for (size_t i = 1; i < len; i++) {
        uint32_t key = a[i];
        size_t j = i;
        while (j > 0 && a[j - 1] > key) {
            a[j] = a[j - 1];
            j--;
        }
        a[j] = key;
    }
}
