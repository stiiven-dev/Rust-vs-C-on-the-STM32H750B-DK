/* Minimal start-up code: what runs between power-on and main().
 * (cortex-m-rt does the same job on the Rust side.)
 *
 *  1. The CPU loads SP and PC from the vector table (first two entries).
 *  2. Reset_Handler enables the FPU, copies .data from flash to RAM,
 *     zeroes .bss, then calls main().
 *
 * We do NOT touch the clocks: the chip runs from its default 64 MHz HSI
 * oscillator, exactly like the Rust build. Cycle counts do not depend on it.
 * Caches are also left at their reset state (OFF).
 */
#include <stdint.h>

extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss;
int main(void);

void Default_Handler(void) { for (;;) { } }

/* Every exception handler defaults to Default_Handler (an endless loop). */
void NMI_Handler(void)        __attribute__((weak, alias("Default_Handler")));
void HardFault_Handler(void)  __attribute__((weak, alias("Default_Handler")));
void MemManage_Handler(void)  __attribute__((weak, alias("Default_Handler")));
void BusFault_Handler(void)   __attribute__((weak, alias("Default_Handler")));
void UsageFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void)        __attribute__((weak, alias("Default_Handler")));
void DebugMon_Handler(void)   __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void)     __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void)    __attribute__((weak, alias("Default_Handler")));

__attribute__((optimize("no-tree-loop-distribute-patterns")))
void Reset_Handler(void)
{
    /* Give the CPU access to the FPU (coprocessors CP10 and CP11). */
    *(volatile uint32_t *)0xE000ED88u |= (0xFu << 20);
    __asm volatile("dsb\n\tisb" ::: "memory");

    /* Copy initialised data from flash to RAM. */
    uint32_t *src = &_sidata;
    uint32_t *dst = &_sdata;
    while (dst < &_edata) { *dst++ = *src++; }

    /* Zero the .bss section. */
    for (dst = &_sbss; dst < &_ebss; ) { *dst++ = 0; }

    main();
    for (;;) { }
}

/* The vector table: 16 entries for the core exceptions. */
__attribute__((section(".isr_vector"), used))
void (* const vector_table[16])(void) = {
    (void (*)(void))(&_estack), /* 0: initial stack pointer */
    Reset_Handler,              /* 1: reset */
    NMI_Handler,                /* 2 */
    HardFault_Handler,          /* 3 */
    MemManage_Handler,          /* 4 */
    BusFault_Handler,           /* 5 */
    UsageFault_Handler,         /* 6 */
    0, 0, 0, 0,                 /* 7-10: reserved */
    SVC_Handler,                /* 11 */
    DebugMon_Handler,           /* 12 */
    0,                          /* 13: reserved */
    PendSV_Handler,             /* 14 */
    SysTick_Handler,            /* 15 */
};
