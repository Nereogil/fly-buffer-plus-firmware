// Vector table relocation + bootloader entry, for running behind FlyBoot/Katapult.
//
// The APM32F072 is a Cortex-M0: NO VTOR register. An app linked at 0x08002000
// must copy its vector table into SRAM at 0x20000000 and set
// SYSCFG->CFGR1 MEM_MODE=0b11 to alias SRAM at 0x00000000. Setting
// VECT_TAB_OFFSET (what board_build.flash_offset does) is an M3/M4 thing and a
// no-op here.
//
// Ordering: runs as a C++ constructor — after SystemInit and __libc_init_array,
// before main(). SysTick is not enabled until HAL_Init() inside the core's
// init(), so no interrupt can fire before the remap is in place.

#include <Arduino.h>
#include <stdint.h>

#define VECTOR_COUNT 48          // 16 core exceptions + 32 IRQs

__attribute__((section(".ram_vector"), used, aligned(4)))
static volatile uint32_t g_ram_vectors[VECTOR_COUNT];

extern "C" uint32_t g_pfnVectors;   // start of .isr_vector, i.e. flash base

// The bootloader leaves a pointer to its request block in the first word of
// RAM. We are about to write the vector table over exactly that word, so grab
// it first. Captured before any .data init touches RAM[0] because .ram_vector
// is NOLOAD and .data now starts above it.
static uint32_t g_boot_request_ptr = 0;

extern "C" __attribute__((constructor(101))) void fly_relocate_vector_table(void) {
    g_boot_request_ptr = *(volatile uint32_t*)0x20000000;

    const uint32_t* src = &g_pfnVectors;
    for (uint32_t i = 0; i < VECTOR_COUNT; ++i) g_ram_vectors[i] = src[i];

    __DSB();
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    SYSCFG->CFGR1 = (SYSCFG->CFGR1 & ~SYSCFG_CFGR1_MEM_MODE) | SYSCFG_CFGR1_MEM_MODE;
    __DSB();
    __ISB();
}

// --------------------------------------------------------------------------
// Reboot into the bootloader, mirroring what stock v2.0.1 does (disassembled
// from its `flyboot` handler at 0x0800A6BC). Every check is a guard: if the
// bootloader is not the expected FlyBoot build we return false and stay in the
// application rather than resetting into nothing.

#define FLYBOOT_MAGIC_1  0x42796C46u   // "FlyB"
#define FLYBOOT_MAGIC_2  0x21746F6Fu   // "oot!"
#define REQUEST_MAGIC_1  0x6CA1589Bu
#define REQUEST_MAGIC_2  0x5984E3FAu

extern "C" bool fly_enter_bootloader(void) {
    // Reset handler of the bootloader, from the vector table at flash base.
    uint32_t reset = *(volatile uint32_t*)0x08000004;

    // The signature sits just below the reset handler; stock requires these
    // two derivations to agree before trusting it.
    uint32_t sig = reset - 9;
    if (((reset - 2) & ~7u) != sig) return false;

    if (*(volatile uint32_t*)(sig)     != FLYBOOT_MAGIC_1) return false;
    if (*(volatile uint32_t*)(sig + 4) != FLYBOOT_MAGIC_2) return false;

    uint32_t req = g_boot_request_ptr;
    if (req == 0) return false;
    if (((req + 7) & ~7u) != req) return false;        // must be 8-byte aligned
    if (req < 0x20000000u || req > 0x20003FF0u) return false;

    __disable_irq();
    *(volatile uint32_t*)(req)     = REQUEST_MAGIC_1;
    *(volatile uint32_t*)(req + 4) = REQUEST_MAGIC_2;
    __DSB();

    NVIC_SystemReset();          // does not return
    return true;
}
