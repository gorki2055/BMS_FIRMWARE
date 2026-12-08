/* Linker Script for N32G45x (BMS Firmware V3.0 Application Image)
 * Verified V3.0 Flash Map:
 *   0x08000000 .. 0x08007FFF : Bootloader (32 KB, outside app image)
 *   0x08008000 .. 0x08024ABF : V3.0 Application Code + Scatterload (117,440 B)
 *   0x08024AC0 .. 0x08027FFF : Free Flash Gap (13,632 B)
 * Verified V3.0 SRAM Map:
 *   0x20000000 (6,040 B)     : Region 1 (.data)
 *   0x20020000 (3,000 B)     : Region 0 (Calibration / RW Config / LUTs)
 *   0x20020BB8 (12,632 B)    : Region 2 (.bss / ZI thermal & voltage windows)
 *   0x20023D10               : Initial_MSP
 */

ENTRY(Reset_Handler)

_estack = 0x20023D10;

MEMORY
{
    FLASH (rx)      : ORIGIN = 0x08008000, LENGTH = 160K
    RAM (xrw)       : ORIGIN = 0x20000000, LENGTH = 128K
    RET_RAM (rw)    : ORIGIN = 0x20020000, LENGTH = 16K
}

SECTIONS
{
    .isr_vector :
    {
        . = ALIGN(4);
        KEEP(*(.isr_vector))
        . = ALIGN(4);
    } >FLASH

    .text :
    {
        . = ALIGN(4);
        *(.text)
        *(.text*)
        *(.rodata)
        *(.rodata*)
        . = ALIGN(4);
        _etext = .;
    } >FLASH

    _sidata = LOADADDR(.data);

    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data)
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } >RAM AT> FLASH

    .bss :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss)
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } >RAM

    .ret_ram (NOLOAD) :
    {
        . = ALIGN(4);
        *(.ret_ram)
    } >RET_RAM
}
