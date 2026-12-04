/*
 * Startup for the application at 0x08004000 (entered by the vendor bootloader).
 *
 * Used instead of the CubeF1 startup_stm32f103xe.s / system_stm32f1xx.c
 * (platformio.ini: board_build.stm32cube.custom_system_setup = yes) because
 * the bootloader may leave interrupts and peripherals running (it uses
 * USART3 for XMODEM). We mask everything first, then relocate the vector
 * table, set up .data/.bss and call main().
 * GPIO is deliberately NOT reset here: board_init_safe() sets each pin
 * explicitly so no output glitches through an undefined state.
 */
#include <stdint.h>
#include "stm32f1xx.h"

#define APP_BASE 0x08004000UL

extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss;
int main(void);

/* ---- CMSIS system interface (replaces system_stm32f1xx.c) --------------- */
uint32_t SystemCoreClock = 8000000U;          /* HSI until SystemClock_Config() */
const uint8_t AHBPrescTable[16] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 6, 7, 8, 9};
const uint8_t APBPrescTable[8] = {0, 0, 0, 0, 1, 2, 3, 4};

void SystemInit(void)
{
    SCB->VTOR = APP_BASE;
    __DSB();
    __ISB();
}

void SystemCoreClockUpdate(void)
{
    uint32_t cfgr = RCC->CFGR, clk;
    switch (cfgr & RCC_CFGR_SWS) {
    case RCC_CFGR_SWS_PLL: {
        uint32_t mul = ((cfgr & RCC_CFGR_PLLMULL) >> RCC_CFGR_PLLMULL_Pos) + 2U;
        if (mul > 16U) mul = 16U;
        uint32_t src = (cfgr & RCC_CFGR_PLLSRC) ? HSE_VALUE : (HSI_VALUE / 2U);
        if ((cfgr & RCC_CFGR_PLLSRC) && (cfgr & RCC_CFGR_PLLXTPRE)) src /= 2U;
        clk = src * mul;
        break;
    }
    case RCC_CFGR_SWS_HSE: clk = HSE_VALUE; break;
    default:               clk = HSI_VALUE; break;
    }
    SystemCoreClock = clk >> AHBPrescTable[(cfgr & RCC_CFGR_HPRE) >> RCC_CFGR_HPRE_Pos];
}

/* ---- vectors --------------------------------------------------------------- */
void Reset_Handler(void) __attribute__((noreturn));
void Default_Handler(void);

#define WEAK_ALIAS __attribute__((weak, alias("Default_Handler")))
void NMI_Handler(void) WEAK_ALIAS;
void HardFault_Handler(void) WEAK_ALIAS;
void MemManage_Handler(void) WEAK_ALIAS;
void BusFault_Handler(void) WEAK_ALIAS;
void UsageFault_Handler(void) WEAK_ALIAS;
void SVC_Handler(void) WEAK_ALIAS;
void DebugMon_Handler(void) WEAK_ALIAS;
void PendSV_Handler(void) WEAK_ALIAS;
void SysTick_Handler(void) WEAK_ALIAS;
void DMA1_Channel1_IRQHandler(void) WEAK_ALIAS;
void USART3_IRQHandler(void) WEAK_ALIAS;

#pragma GCC diagnostic ignored "-Woverride-init"

/* 16 core + 60 device vectors = 76 entries (STM32F103 high density) */
__attribute__((section(".isr_vector"), used))
const void *const vector_table[76] = {
    &_estack,
    Reset_Handler,
    NMI_Handler,
    HardFault_Handler,
    MemManage_Handler,
    BusFault_Handler,
    UsageFault_Handler,
    0, 0, 0, 0,
    SVC_Handler,
    DebugMon_Handler,
    0,
    PendSV_Handler,
    SysTick_Handler,
    [16 ... 75] = Default_Handler,
    [16 + DMA1_Channel1_IRQn] = DMA1_Channel1_IRQHandler,
    [16 + USART3_IRQn] = USART3_IRQHandler,
};

/*
 * CAT "UP1;" leaves a magic at 0x2000FFF0 and resets (see bootjump.c). The
 * check runs first, without stack or RAM init, so the bootloader's RAM is
 * still intact when its update routine is re-entered.
 */
void bootjump_trampoline(void) __attribute__((noreturn));
static void Reset_Handler_C(void) __attribute__((noreturn, used));

__attribute__((naked, noreturn)) void Reset_Handler(void)
{
    __asm volatile(
        "ldr  r0, =0x2000FFF0   \n"
        "ldr  r1, [r0]          \n"
        "ldr  r2, =0x55504454   \n"
        "cmp  r1, r2            \n"
        "bne  1f                \n"
        "ldr  r1, [r0, #4]      \n"
        "ldr  r2, =0xAAAFBBAB   \n"
        "cmp  r1, r2            \n"
        "bne  1f                \n"
        "movs r1, #0            \n"
        "str  r1, [r0]          \n"
        "str  r1, [r0, #4]      \n"
        "b    bootjump_trampoline \n"
        "1:                     \n"
        "b    Reset_Handler_C   \n"
        ".ltorg                 \n");
}

static void Reset_Handler_C(void)
{
    __disable_irq();

    /* silence whatever the bootloader left enabled */
    SysTick->CTRL = 0;
    for (int i = 0; i < 8; i++) {
        NVIC->ICER[i] = 0xFFFFFFFFUL;
        NVIC->ICPR[i] = 0xFFFFFFFFUL;
    }
    SystemInit();

    uint32_t *src = &_sidata, *dst = &_sdata;
    while (dst < &_edata) *dst++ = *src++;
    for (dst = &_sbss; dst < &_ebss; ) *dst++ = 0;

    __enable_irq();
    main();
    for (;;) { }
}

/*
 * Any unexpected fault or interrupt: drive RF-relevant outputs to idle and
 * stop. PWR_EN stays as it is so the user can still power down with the key.
 * Register access only, so this works even if the HAL state is broken.
 */
void Default_Handler(void)
{
    __disable_irq();
    GPIOB->BSRR = GPIO_BSRR_BR1;                       /* PA_PEN off */
    GPIOE->BSRR = GPIO_BSRR_BR4 | GPIO_BSRR_BR5;       /* ATU_EN, TUNE off */
    for (;;) {
        if (!(GPIOE->IDR & GPIO_IDR_IDR2))             /* PWR_KEY pressed */
            GPIOE->BSRR = GPIO_BSRR_BR3;               /* release PWR_EN */
    }
}
