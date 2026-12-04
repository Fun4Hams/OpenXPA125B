/*
 * CAT-triggered firmware update (CAT "UP1;").
 *
 * The vendor bootloader (0x08000000..0x08003FFF, "Bootloader V1.0.00",
 * Sep 5 2018) only enters update mode when PA (PB9) and BAND (PE0) are held
 * at power-on; there is no software trigger, and with an erased application
 * it just hangs. So the update mode is reached like this:
 *
 *   1. bootjump_enter_update(): PA_PEN/TUNE off, write a 2-word magic to
 *      BOOTJUMP_MAGIC_ADDR and NVIC_SystemReset(). That RAM is outside both
 *      this application's 32 KiB and the bootloader's RAM (< 0x20000F68),
 *      and a system reset keeps SRAM contents.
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

void bootjump_enter_update(void)
{
    pin_set(PIN_PA_PEN, false);
    pin_set(PIN_TUNE, false);
    __disable_irq();
    volatile uint32_t *m = (volatile uint32_t *)BOOTJUMP_MAGIC_ADDR;
    m[0] = BOOTJUMP_MAGIC0;
    m[1] = BOOTJUMP_MAGIC1;
    __DSB();
    NVIC_SystemReset();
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
