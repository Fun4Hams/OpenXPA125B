/*
 * Linker script for the XPA125B application image.
 *
 * 0x08000000..0x08003FFF  vendor bootloader (XMODEM updater) - do not touch
 * 0x08004000..0x0807FFFF  application (this image), entered by the bootloader
 *                         through the vector table at 0x08004000
 * 0x20000000..0x2000FFFF  SRAM (64 KiB)
 *
 * The stock application is linked for the same address.
 *
 * Initial SP: the vendor bootloader refuses to start an application whose
 * initial SP it does not like ("Cannot not find an application"). Stock uses
 * 0x20008428; an image with SP = 0x20010000 (end of the 64 KiB SRAM) was
 * rejected. We therefore use only the lower 32 KiB, like stock, and start the
 * stack at 0x20008000, which passes any address-mask or upper-bound test that
 * the stock SP passes.
 */

ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08004000, LENGTH = 512K - 16K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 32K
}

_estack = ORIGIN(RAM) + LENGTH(RAM);
_min_stack = 0x800;

SECTIONS
{
    .isr_vector :
    {
        . = ALIGN(4);
        KEEP(*(.isr_vector))
        . = ALIGN(4);
    } > FLASH

    .text :
    {
        . = ALIGN(4);
        *(.text*)
        *(.rodata*)
        *(.glue_7) *(.glue_7t) *(.eh_frame)
        KEEP(*(.init)) KEEP(*(.fini))
        . = ALIGN(4);
        _etext = .;
    } > FLASH

    .ARM.exidx : { *(.ARM.exidx* .gnu.linkonce.armexidx.*) } > FLASH

    _sidata = LOADADDR(.data);

    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > FLASH

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
        end = .;
        _end = .;
    } > RAM

    ._stack_check (NOLOAD) :
    {
        . = ALIGN(8);
        . = . + _min_stack;
    } > RAM
}
