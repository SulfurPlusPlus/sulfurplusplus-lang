/* Basic ESP32 startup code (crt0) for Sulfur++ AOT compilation */
.section .text, "ax"
.global main
.global _start

_start:
  /* Initialize stack pointer */
  movi a1, 0x3ffb0000 + 0x1000
  addi sp, a1, 0

  /* Call main */
  call main

  /* Infinite loop (main should not return) */
hang:
  j hang
