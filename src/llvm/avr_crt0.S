/* AVR startup code (crt0) for Sulfur++ AOT compilation */
.global main
.global __do_copy_data
.global __do_clear_bss
.global __do_init

.section .vectors, "ax"
.org 0
  rjmp __do_init

.section .text
__do_init:
  /* Initialize stack pointer */
  ldi r16, hi8(RAMEND)
  out __SP_H__, r16
  ldi r16, lo8(RAMEND)
  out __SP_L__, r16

  /* Copy .data from flash to RAM */
  rcall __do_copy_data

  /* Clear .bss */
  rcall __do_clear_bss

  /* Call main */
  rcall main

  /* Infinite loop (main should not return) */
hang:
  rjmp hang

__do_copy_data:
  ldi r16, hi8(_data_start)
  ldi r17, lo8(_data_start)
  ldi r18, hi8(_data_end)
  ldi r19, lo8(_data_end)
  ldi r22, hi8(_text_end)
  ldi r23, lo8(_text_end)
  sub r18, r22
  sbc r19, r23
  breq 2f
  ldi r30, lo8(_text_end)
  ldi r31, hi8(_text_end)
  ldi r26, lo8(_data_start)
  ldi r27, hi8(_data_start)
1:
  lpm r0, Z+
  st X+, r0
  sbiw r18, 1
  brne 1b
2:
  ret

__do_clear_bss:
  ldi r16, hi8(_bss_start)
  ldi r17, lo8(_bss_start)
  ldi r18, hi8(_bss_end)
  ldi r19, lo8(_bss_end)
  sub r18, r16
  sbc r19, r17
  breq 2f
  ldi r30, lo8(_bss_start)
  ldi r31, hi8(_bss_start)
  clr r1
1:
  st X+, r1
  sbiw r18, 1
  brne 1b
2:
  ret
