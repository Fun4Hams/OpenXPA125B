/*
 * CAT-triggered firmware update (CAT "UP1;").
 *
 * The vendor bootloader (0x08000000..0x08003FFF, "Bootloader V1.0.00",
 * Sep 5 2018) only enters update mode when PA (PB9) and BAND (PE0) are held
 * at power-on; there is no software trigger, and with an erased application
 * it just hangs. So the update mode is reached like this:
 *
 *   1. bootjump_enter_update(): PA_PEN/TUNE off, PWR_EN kept high, write a
 *      2-word magic to BOOTJUMP_MAGIC_ADDR (outside both this application's
 *      32 KiB and the bootloader's RAM < 0x20000F68), put the peripherals
 *      back to reset state and start the bootloader from its reset vector
 *      (no hardware reset, see below).
 *   2. The bootloader boots normally (keys released): clocks, GPIO, PWR_EN
 *      released, jump to this application.
 *   3. Reset_Handler (startup.c) sees the magic before touching any RAM,
 *      clears it and branches to bootjump_trampoline(), which does what the
 *      bootloader's own update path does after the key check:
 *         PWR_EN high (the bootloader released it before jumping here),
 *         MSP = bootloader stack, USART3 init (0x0800103C), LCD init
 *         (0x0800034C), then continue at 0x080017AA = "Erasing Flash..",
 *         erase 0x08004000.., "Waiting Connect..", XMODEM-1K receive.
 *      The bootloader's .data/.bss are still intact (step 2 just ran it),
 *      VTOR still points at the bootloader, and its delays are busy loops.
 *
 * Addresses are only valid for that exact bootloader, so UP is refused
 * unless the CRC-32 of the whole 16 KiB bootloader matches.
 */
#include <stdint.h>
#include "bootjump.h"
#include "board.h"

#define BOOT_BASE          0x08000000u
#define BOOT_SIZE          0x4000u
#define BOOT_CRC32_V1_0_00 0x4963BFD4u      /* zlib CRC-32 of 0x08000000..0x08003FFF */

/* shared with startup.c */
#define BOOTJUMP_MAGIC_ADDR 0x2000FFF0u
#define BOOTJUMP_MAGIC0     0x55504454u     /* "UPDT" */
#define BOOTJUMP_MAGIC1     0xAAAFBBABu     /* ~MAGIC0 */

static uint32_t crc32(const volatile uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

bool bootjump_supported(void)
{
    static int8_t known = -1;                 /* the bootloader cannot change */
    if (known < 0)
        known = crc32((const volatile uint8_t *)BOOT_BASE, BOOT_SIZE) == BOOT_CRC32_V1_0_00;
    return known == 1;
}

/*
 * No NVIC_SystemReset() here: a hardware reset floats PE3 (PWR_EN), and the
 * 1 nF / 20 kOhm on the Q11 base only bridges ~20 us, while the bootloader
 * needs milliseconds (clock start-up) before it drives PE3 again. With the
 * power key released the unit then switches off (seen on hardware with
 * 0.3.0). Instead the peripherals this firmware uses are put back to their
 * reset state, the clock goes back to HSI, and the bootloader is started
 * from its reset vector with PE3 still driven high. The only low phase left
 * is the bootloader's own "release PWR_EN, jump to the application" step,
 * about 40 instructions until bootjump_trampoline() sets it again (~1 us).
 */
void bootjump_enter_update(void)
{
    __disable_irq();

    /* RF idle, ATU relays off, power hold on */
    GPIOB->BSRR = GPIO_BSRR_BR1;                          /* PA_PEN */
    GPIOE->BSRR = GPIO_BSRR_BR4 | GPIO_BSRR_BR5 |         /* ATU_EN, TUNE */
                  GPIO_BSRR_BS3;                          /* PWR_EN */

    volatile uint32_t *m = (volatile uint32_t *)BOOTJUMP_MAGIC_ADDR;
    m[0] = BOOTJUMP_MAGIC0;
    m[1] = BOOTJUMP_MAGIC1;

    /* interrupts and timers off */
    SysTick->CTRL = 0;
    SysTick->VAL = 0;
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;
    for (int i = 0; i < 8; i++) {
        NVIC->ICER[i] = 0xFFFFFFFFu;
        NVIC->ICPR[i] = 0xFFFFFFFFu;
    }
    DMA1_Channel1->CCR = 0;
    DMA1->IFCR = 0x0FFFFFFFu;

    /* the peripherals this firmware uses back to reset state; GPIO and AFIO
     * are left alone so no output (PWR_EN, PA_PEN) changes here, the
     * bootloader configures the pins it needs itself */
    const uint32_t apb1 = RCC_APB1RSTR_USART3RST | RCC_APB1RSTR_SPI2RST | RCC_APB1RSTR_DACRST;
    const uint32_t apb2 = RCC_APB2RSTR_ADC1RST | RCC_APB2RSTR_TIM1RST;
    RCC->APB1RSTR |= apb1;
    RCC->APB2RSTR |= apb2;
    RCC->APB1RSTR &= ~apb1;
    RCC->APB2RSTR &= ~apb2;
    RCC->AHBENR &= ~RCC_AHBENR_DMA1EN;
    RCC->APB1ENR &= ~(RCC_APB1ENR_USART3EN | RCC_APB1ENR_SPI2EN | RCC_APB1ENR_DACEN);
    RCC->APB2ENR &= ~(RCC_APB2ENR_ADC1EN | RCC_APB2ENR_TIM1EN);

    /* system clock back to HSI 8 MHz, PLL off, flash latency 0 (reset values) */
    RCC->CR |= RCC_CR_HSION;
    while (!(RCC->CR & RCC_CR_HSIRDY)) { }
    RCC->CFGR &= ~RCC_CFGR_SW;
    while (RCC->CFGR & RCC_CFGR_SWS) { }
    RCC->CR &= ~(RCC_CR_PLLON | RCC_CR_HSEON | RCC_CR_CSSON);
    while (RCC->CR & RCC_CR_PLLRDY) { }
    RCC->CR &= ~RCC_CR_HSEBYP;
    RCC->CFGR = 0;
    RCC->CIR = 0x009F0000u;                               /* clear ready flags, no IRQs */
    FLASH->ACR = 0x30u;

    /* start the bootloader like after a reset */
    SCB->VTOR = BOOT_BASE;
    __DSB();
    __ISB();
    uint32_t sp = ((const volatile uint32_t *)BOOT_BASE)[0];
    uint32_t pc = ((const volatile uint32_t *)BOOT_BASE)[1];
    __asm volatile(
        "msr  msp, %0  \n"
        "cpsie i       \n"
        "bx   %1       \n"
        :: "r"(sp), "r"(pc) : "memory");
    for (;;) { }
}

/*
 * Entered from Reset_Handler with the magic found (and cleared), before any
 * RAM or peripheral init of this application. Never returns.
 */
__attribute__((naked, noreturn, used)) void bootjump_trampoline(void)
{
    __asm volatile(
        "ldr  r0, =0x40011810   \n"   /* GPIOE->BSRR */
        "movs r1, #8            \n"   /* PE3 = PWR_EN high: keep the unit on */
        "str  r1, [r0]          \n"
        "ldr  r0, =0x20000F58   \n"   /* bootloader main()'s stack */
        "msr  msp, r0           \n"
        "ldr  r0, =0x0800103D   \n"   /* USART3 115200 8N1 */
        "blx  r0                \n"
        "movs r0, #1            \n"
        "ldr  r1, =0x0800054D   \n"   /* delay */
        "blx  r1                \n"
        "ldr  r0, =0x0800034D   \n"   /* LCD init */
        "blx  r0                \n"
        "movs r0, #1            \n"
        "ldr  r1, =0x0800054D   \n"
        "blx  r1                \n"
        "movs r4, #0            \n"   /* main()'s locals as initialised there */
        "movs r5, #0            \n"
        "movs r6, #0            \n"
        "movs r7, #0            \n"
        "mov  r8, r7            \n"
        "ldr  r0, =0x080017AB   \n"   /* update path: erase + XMODEM */
        "bx   r0                \n"
        ".ltorg                 \n");
}
