@ SK6812 / SK6805 bit-bang driver for the STM32C071 at 48 MHz (20.83 ns per cycle).
@
@ Runs from SRAM (.ramfunc, copied at startup), so there are no flash wait states
@ and every cycle count below is exact. The GPIO ports are on the Cortex-M0+
@ single-cycle IOPORT, so each STR to BSRR/BRR takes one cycle.
@
@ Bit timing (LED datasheets: T0H 0.3 us, T1H 0.6 us, +/-0.15 us; period 1.25 us):
@   "0": high 15 cycles = 0.31 us, period 60 cycles = 1.25 us
@   "1": high 31 cycles = 0.65 us, period 59 cycles = 1.23 us
@ A byte boundary adds 7 cycles (0.15 us) to the low time, which the LEDs ignore.
@
@ void sk_send(const uint8_t *buf, uint32_t len, uint32_t pinmask, uint32_t gpio_base)
@ Call with interrupts disabled. Sends MSB first; buf holds G,R,B per LED.

    .syntax unified
    .cpu cortex-m0plus
    .thumb

@ 3*n cycles: movs (1) + n*subs (1) + (n-1)*taken bne (2) + final bne (1)
    .macro DELAY3 n
    movs r6, #\n
1:  subs r6, #1
    bne 1b
    .endm

    .section .ramfunc,"ax",%progbits
    .align 2
    .global sk_send
    .type sk_send, %function
    .thumb_func
sk_send:
    push {r4-r6, lr}
    cmp r1, #0
    beq 9f

2:  ldrb r4, [r0]               @ next byte
    adds r0, #1
    lsls r4, r4, #24            @ byte to bits 31:24
    movs r5, #8

3:  str r2, [r3, #0x18]         @ BSRR: pin high                      t = 0
    lsls r4, r4, #1             @ carry = data bit                    1
    bcs 4f                      @ 1 not taken, 2 taken
    DELAY3 4                    @ 12                                  T0H = 15
    str r2, [r3, #0x28]         @ BRR: pin low
    DELAY3 13                   @ 39
    b 5f                        @ 2
4:  DELAY3 9                    @ 27                                  T1H = 31
    str r2, [r3, #0x28]         @ BRR: pin low
    DELAY3 8                    @ 24
5:  subs r5, #1                 @ 1
    bne 3b                      @ 2
    subs r1, #1
    bne 2b

9:  pop {r4-r6, pc}
    .size sk_send, . - sk_send
