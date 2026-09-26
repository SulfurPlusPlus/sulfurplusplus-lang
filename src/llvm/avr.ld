/* Basic AVR linker script for Sulfur++ AOT compilation (ATmega328P) */
MEMORY
{
  text   : org = 0x0000, len = 0x8000
  data   : org = 0x0100, len = 0x0800
  eeprom : org = 0x0000, len = 0x0400
}

SECTIONS
{
  .text : {
    _text_start = .;
    *(.vectors)
    *(.text .text.*)
    *(.rodata .rodata.*)
    _text_end = .;
  } > text

  .data : {
    _data_start = .;
    *(.data .data.*)
    *(.bss .bss.*)
    _data_end = .;
  } > data

  .eeprom : {
    *(.eeprom .eeprom.*)
  } > eeprom

  /DISCARD/ : {
    *(.comment .note .eh_frame .jcr)
  }
}
