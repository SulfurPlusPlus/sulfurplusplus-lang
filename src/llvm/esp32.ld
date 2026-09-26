/* Basic ESP32 linker script for Sulfur++ AOT compilation */
MEMORY
{
  irom0_0_seg : org = 0x400d0000, len = 0x320000
  dram0_0_seg : org = 0x3ffb0000, len = 0x20000
  rodata_seg  : org = 0x3ff80000, len = 0x80000
}

SECTIONS
{
  .text : {
    _text_start = .;
    *(.text .text.*)
    *(.rodata .rodata.*)
    _text_end = .;
  } > irom0_0_seg

  .data : {
    _data_start = .;
    *(.data .data.*)
    *(.bss .bss.*)
    _data_end = .;
  } > dram0_0_seg

  /DISCARD/ : {
    *(.comment .note .eh_frame .jcr)
  }
}
