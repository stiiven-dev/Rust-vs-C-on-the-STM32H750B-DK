/* C side of the Rust-vs-C benchmark on the STM32H750B-DK.
 * Mirrors rust/src/main.rs step by step, with the same data and the same output format. */
#include <stdint.h>
#include <string.h>
#include "SEGGER_RTT.h"
#include "kernels.h"

#define RUNS      50
#define CRC_LEN   1024
#define SORT_LEN  256
#define MM        (MAT_N * MAT_N)

/* Registers we need, addressed directly so no vendor headers are required. */
#define SCB_CCR     (*(volatile uint32_t *)0xE000ED14u) /* bit 17 = I-cache on, bit 16 = D-cache on */
#define DEMCR       (*(volatile uint32_t *)0xE000EDFCu) /* bit 24 TRCENA: powers up the DWT */
#define DWT_CTRL    (*(volatile uint32_t *)0xE0001000u) /* bit 0 CYCCNTENA */
#define DWT_CYCCNT  (*(volatile uint32_t *)0xE0001004u) /* the cycle counter */
#define DWT_LAR     (*(volatile uint32_t *)0xE0001FB0u) /* lock access register (Cortex-M7) */

/* Compiler barrier: the optimiser must assume the pointer may have changed. This is the C
 * equivalent of Rust's black_box(): it stops the compiler pre-computing or deleting work. */
#define HIDE(p) __asm volatile("" : "+r"(p) : : "memory")

static uint32_t lcg(uint32_t *state)
{
    *state = *state * 1664525u + 1013904223u;
    return *state;
}

static uint32_t cycles(void) { return DWT_CYCCNT; }

/* Sort the samples, print min / median / max and the output checksum. */
static void summarize(const char *name, uint32_t *s, uint32_t check)
{
    for (int i = 1; i < RUNS; i++) {
        uint32_t key = s[i];
        int j = i;
        while (j > 0 && s[j - 1] > key) { s[j] = s[j - 1]; j--; }
        s[j] = key;
    }
    SEGGER_RTT_printf(0, "RESULT,%s,%u,%u,%u,%u\n", name, s[0], s[RUNS / 2], s[RUNS - 1], check);
}

static uint8_t  crc_buf[CRC_LEN];
static float    ma[MM], mb[MM], mc[MM];
static uint32_t sort_src[SORT_LEN], sort_work[SORT_LEN];
static uint32_t samples[RUNS];

int main(void)
{
    SEGGER_RTT_Init();

    /* 1. Turn on the cycle counter. */
    DEMCR |= (1u << 24);
    DWT_LAR = 0xC5ACCE55u;
    DWT_CYCCNT = 0;
    DWT_CTRL |= 1u;

#ifdef ICACHE_ON
    /* Optional (make CACHE=1): invalidate the whole instruction cache (write to ICIALLU),
     * then switch it on (CCR bit 17). This is what CMSIS's SCB_EnableICache() does.
     * The data cache stays off: our data is in DTCM RAM, which is never cached. */
    *(volatile uint32_t *)0xE000EF50u = 0;
    __asm volatile("dsb\n\tisb" ::: "memory");
    SCB_CCR |= (1u << 17);
    __asm volatile("dsb\n\tisb" ::: "memory");
#endif

    /* 2. Record the setup (caches are off after reset). */
    SEGGER_RTT_printf(0, "CONFIG,lang=c,icache=%u,dcache=%u\n",
                      (SCB_CCR >> 17) & 1u, (SCB_CCR >> 16) & 1u);

    /* 3. Deterministic input data: same generator and order as Rust. */
    uint32_t seed = 0x12345678u;
    HIDE(seed); /* the seed must look unknown to the compiler */
    for (int i = 0; i < CRC_LEN; i++) crc_buf[i] = (uint8_t)(lcg(&seed) >> 24);
    for (int i = 0; i < MM; i++) ma[i] = (float)(lcg(&seed) >> 16) / 65536.0f;
    for (int i = 0; i < MM; i++) mb[i] = (float)(lcg(&seed) >> 16) / 65536.0f;
    for (int i = 0; i < SORT_LEN; i++) sort_src[i] = lcg(&seed);

    /* 4. Overhead: two counter reads back to back. */
    for (int r = 0; r < RUNS; r++) {
        uint32_t t0 = cycles();
        uint32_t t1 = cycles();
        samples[r] = t1 - t0;
    }
    summarize("overhead", samples, 0);

    /* 5. CRC-32 over 1 KiB (one warm-up, then RUNS timed runs). */
    const uint8_t *cb = crc_buf; HIDE(cb);
    (void)k_crc32(cb, CRC_LEN);
    uint32_t crc = 0;
    for (int r = 0; r < RUNS; r++) {
        const uint8_t *d = crc_buf; HIDE(d);
        uint32_t t0 = cycles();
        uint32_t v = k_crc32(d, CRC_LEN);
        uint32_t t1 = cycles();
        crc = v;
        samples[r] = t1 - t0;
    }
    summarize("crc32_1k", samples, crc);

    /* 6. 16x16 float matrix multiply. */
    k_matmul(ma, mb, mc);
    for (int r = 0; r < RUNS; r++) {
        const float *a = ma; const float *b = mb; float *c = mc;
        HIDE(a); HIDE(b); HIDE(c);
        uint32_t t0 = cycles();
        k_matmul(a, b, c);
        uint32_t t1 = cycles();
        samples[r] = t1 - t0;
    }
    uint32_t mm_check = 0;
    for (int i = 0; i < MM; i++) {
        uint32_t bits;
        memcpy(&bits, &mc[i], sizeof bits); /* reinterpret float as its raw bits */
        mm_check += bits;
    }
    summarize("matmul_16x16_f32", samples, mm_check);

    /* 7. Insertion sort of 256 u32 (re-copy the unsorted data before every run, untimed). */
    memcpy(sort_work, sort_src, sizeof sort_work);
    k_sort(sort_work, SORT_LEN);
    for (int r = 0; r < RUNS; r++) {
        memcpy(sort_work, sort_src, sizeof sort_work);
        uint32_t *w = sort_work; HIDE(w);
        uint32_t t0 = cycles();
        k_sort(w, SORT_LEN);
        uint32_t t1 = cycles();
        samples[r] = t1 - t0;
    }
    uint32_t sort_check = 0;
    for (int i = 0; i < SORT_LEN; i++) sort_check += sort_work[i] * (uint32_t)(i + 1);
    summarize("sort_256_u32", samples, sort_check);

    SEGGER_RTT_printf(0, "DONE\n");
    for (;;) { __asm volatile("bkpt #0"); }
}
