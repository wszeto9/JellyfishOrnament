/*
 * Jellyfish Ornament - LED test firmware (STM32C071G8UxN, U3)
 *
 * Two SK6812-family chains, from JellyfishOrnament.kicad_sch:
 *   NEOPX_BODY  PB8 -> U5 U6 U7 U8 U9 U10 U11 U12   (8x SK6812D-EC3210R)
 *   NEOPX_TENT  PA2 -> U13 U14 U15 U16 U17          (4x SK6812-EC20, 1x SK6805-EC14)
 *
 * Test sequence (repeats forever):
 *   1. Walk:    one LED at a time, body chain then tentacles, in chain order.
 *               Each LED shows red, green, blue, then stays dim white, so the
 *               lit count shows how far the data got. If the walk stops at an
 *               LED, that LED or the one before it is not passing data on.
 *               A wrong colour in a step means a dead channel or the wrong
 *               colour order for that part.
 *   2. Solid:   every LED red, green, blue, white for 1 s each.
 *   3. Rainbow: 10 s of moving colour on both chains.
 *
 * USB update without BOOT0 ("double plug"):
 *   At power-up every LED glows dim blue for 1 s. Unplug while it is blue and
 *   plug back in: the board starts ST's ROM USB DFU bootloader instead of this
 *   program, and shows up as "STM32 BOOTLOADER" (0483:DF11). Flash it with
 *   STM32CubeProgrammer (port USB) or dfu-util. Any reset in that window
 *   counts, but not one in the first 100 ms, so a bouncing USB plug does not
 *   trigger it.
 *
 *   How: the last flash page holds a log of 8-byte marks. 100 ms after boot
 *   the program writes ARMED; after the blue second it writes CLEAR. A boot
 *   that finds ARMED as the last mark knows the previous run was cut off in
 *   the window, writes CLEAR (so the next plug-in runs normally) and jumps to
 *   the bootloader. Marks fill empty slots, so the page is erased only once
 *   every 128 boots.
 *
 * No HAL or CMSIS: register addresses come from ST's STM32C071.svd.
 */
#include <stdint.h>

#define REG(a)        (*(volatile uint32_t *)(a))

/* RCC, FLASH */
#define RCC_CR        REG(0x40021000u)
#define RCC_CFGR      REG(0x40021008u)
#define RCC_IOPENR    REG(0x40021034u)
#define FLASH_ACR     REG(0x40022000u)
#define FLASH_KEYR    REG(0x40022008u)
#define FLASH_SR      REG(0x40022010u)
#define FLASH_CR      REG(0x40022014u)
#define RCC_APBENR2   REG(0x40021040u)
#define SYSCFG_CFGR1  REG(0x40010000u)
#define SCB_VTOR      REG(0xE000ED08u)

/* GPIO (IOPORT) */
#define GPIOA_BASE    0x50000000u
#define GPIOB_BASE    0x50000400u
#define GPIO_MODER(p)   REG((p) + 0x00u)
#define GPIO_OSPEEDR(p) REG((p) + 0x08u)
#define GPIO_BRR(p)     REG((p) + 0x28u)

/* SysTick */
#define SYST_CSR      REG(0xE000E010u)
#define SYST_RVR      REG(0xE000E014u)
#define SYST_CVR      REG(0xE000E018u)

#define SYSCLK_HZ     48000000u

/* Board */
#define BODY_PORT     GPIOB_BASE
#define BODY_PIN      8u
#define BODY_COUNT    8u
#define TENT_PORT     GPIOA_BASE
#define TENT_PIN      2u
#define TENT_COUNT    5u

/* 0-255. Keeps 13 LEDs at full white near 100 mA instead of ~600 mA from USB. */
#define BRIGHTNESS    48u
#define DIM           8u

/* In sk6812.S, placed in SRAM: needs a long call from flash. */
__attribute__((long_call))
void sk_send(const uint8_t *buf, uint32_t len, uint32_t pinmask, uint32_t gpio_base);

static uint8_t body[BODY_COUNT * 3];
static uint8_t tent[TENT_COUNT * 3];

/* ---------------------------------------------------------------- clocks */

static void clock_init(void)
{
    /* 48 MHz needs one flash wait state; set it before speeding up. */
    FLASH_ACR = (FLASH_ACR & ~7u) | 1u;
    while ((FLASH_ACR & 7u) != 1u) { }

    /* SYSCLK = HSISYS = HSI48 / HSIDIV / SYSDIV. Reset is /4 /1 = 12 MHz. */
    RCC_CR &= ~((7u << 11) | (7u << 2));    /* HSIDIV = /1, SYSDIV = /1 */
    while (!(RCC_CR & (1u << 10))) { }      /* HSIRDY */
    while ((RCC_CFGR & (7u << 3)) != 0u) { } /* SWS = HSISYS */
}

static void delay_ms(uint32_t ms)
{
    SYST_RVR = SYSCLK_HZ / 1000u - 1u;
    SYST_CVR = 0u;
    SYST_CSR = 5u;                          /* enable, processor clock, no IRQ */
    while (ms--) {
        while (!(SYST_CSR & (1u << 16))) { } /* COUNTFLAG */
    }
    SYST_CSR = 0u;
}

/* ------------------------------------------------------------------ GPIO */

static void pin_output(uint32_t port, uint32_t pin)
{
    GPIO_BRR(port) = 1u << pin;                                         /* idle low */
    GPIO_OSPEEDR(port) = (GPIO_OSPEEDR(port) & ~(3u << (pin * 2))) | (2u << (pin * 2));
    GPIO_MODER(port)   = (GPIO_MODER(port)   & ~(3u << (pin * 2))) | (1u << (pin * 2));
}

static void gpio_init(void)
{
    RCC_IOPENR |= (1u << 0) | (1u << 1);    /* GPIOA, GPIOB */
    (void)RCC_IOPENR;
    pin_output(BODY_PORT, BODY_PIN);
    pin_output(TENT_PORT, TENT_PIN);
}

/* ------------------------------------------------------------------ LEDs */

static uint8_t scale(uint8_t v, uint8_t level)
{
    return (uint8_t)(((uint32_t)v * level + 127u) / 255u);
}

/*
 * Tentacle output trim, per LED and channel (R, G, B; 255 = unchanged).
 * U17 is an SK6805-EC14, which at full brightness gives roughly a tenth of the
 * light of the SK6812-EC20s. U16 is trimmed so that its light is halfway
 * (linear light) between U15 and U17 at full brightness, making the tip taper.
 *
 * Measured 2026-12-18 with a webcam through four layers of paper: U14 + U16
 * at these levels gave the same total light as U15 + U17 at 255. The EC20's
 * light follows a power law in its PWM value (gamma ~1.7), so the trim keeps
 * U16 at the same fraction of U15 at every brightness. U17 is close to
 * linear, so the U15:U17 ratio, and with it the exact midpoint, holds only
 * at full brightness.
 */
static const uint8_t tent_trim[TENT_COUNT][3] = {
    { 255, 255, 255 },  /* U13 */
    { 255, 255, 255 },  /* U14 */
    { 255, 255, 255 },  /* U15 */
    { 169, 176, 166 },  /* U16: midpoint of U15 and U17 */
    { 255, 255, 255 },  /* U17 */
};

static uint8_t scale(uint8_t v, uint8_t level);

static void set(uint8_t *chain, uint32_t i, uint8_t r, uint8_t g, uint8_t b)
{
    if (chain == tent) {
        r = scale(r, tent_trim[i][0]);
        g = scale(g, tent_trim[i][1]);
        b = scale(b, tent_trim[i][2]);
    }
    chain[i * 3 + 0] = g;                   /* SK6812 / SK6805 order: G, R, B */
    chain[i * 3 + 1] = r;
    chain[i * 3 + 2] = b;
}

static void fill(uint8_t r, uint8_t g, uint8_t b)
{
    for (uint32_t i = 0; i < BODY_COUNT; i++) set(body, i, r, g, b);
    for (uint32_t i = 0; i < TENT_COUNT; i++) set(tent, i, r, g, b);
}

static void show(void)
{
    __asm volatile ("cpsid i" ::: "memory");
    sk_send(body, sizeof body, 1u << BODY_PIN, BODY_PORT);
    sk_send(tent, sizeof tent, 1u << TENT_PIN, TENT_PORT);
    __asm volatile ("cpsie i" ::: "memory");
    delay_ms(1);                            /* latch: >80 us low */
}

/* 0-255 around the colour wheel, at full scale. */
static void wheel(uint8_t pos, uint8_t *r, uint8_t *g, uint8_t *b)
{
    if (pos < 85)       { *r = 255 - pos * 3; *g = pos * 3;       *b = 0; }
    else if (pos < 170) { pos -= 85;  *r = 0; *g = 255 - pos * 3; *b = pos * 3; }
    else                { pos -= 170; *r = pos * 3; *g = 0;       *b = 255 - pos * 3; }
}

/* ------------------------------------------------- double-plug DFU entry */

#define SYSMEM_BASE     0x1FFF0000u         /* ROM bootloader vector table */
#define DFU_PAGE        31u                 /* last 2 KB page */
#define DFU_PAGE_ADDR   0x0800F800u
#define DFU_SLOTS       (2048u / 8u)
#define MARK_ARMED      0x444D5241u         /* "ARMD" */
#define MARK_CLEAR      0x00000000u
#define MARK_NONE       0xFFFFFFFFu         /* erased */
#define DFU_IGNORE_MS   100u                /* resets this early don't count */
#define DFU_WINDOW_MS   1000u

#define FLASH_SR_BSY1   (1u << 16)
#define FLASH_SR_CFGBSY (1u << 18)
#define FLASH_SR_ERRORS 0x0000C3FBu         /* EOP + every error flag */
#define FLASH_CR_PG     (1u << 0)
#define FLASH_CR_PER    (1u << 1)
#define FLASH_CR_STRT   (1u << 16)
#define FLASH_CR_LOCK   (1u << 31)

static volatile uint32_t *dfu_slot(uint32_t i)
{
    return (volatile uint32_t *)(DFU_PAGE_ADDR + i * 8u);
}

static uint32_t dfu_free_slot(void)
{
    uint32_t i = 0;
    while (i < DFU_SLOTS && (dfu_slot(i)[0] != MARK_NONE || dfu_slot(i)[1] != MARK_NONE)) i++;
    return i;
}

static uint32_t dfu_last_mark(void)
{
    uint32_t i = dfu_free_slot();
    return i ? dfu_slot(i - 1)[0] : MARK_NONE;
}

static void flash_ready(void)
{
    while (FLASH_SR & (FLASH_SR_BSY1 | FLASH_SR_CFGBSY)) { }
    FLASH_SR = FLASH_SR_ERRORS;
}

static void dfu_mark(uint32_t mark)
{
    uint32_t i = dfu_free_slot();

    if (FLASH_CR & FLASH_CR_LOCK) {
        FLASH_KEYR = 0x45670123u;
        FLASH_KEYR = 0xCDEF89ABu;
    }
    if (i == DFU_SLOTS) {                   /* page full: erase it */
        flash_ready();
        FLASH_CR = (FLASH_CR & ~(0x3Fu << 3)) | (DFU_PAGE << 3) | FLASH_CR_PER;
        FLASH_CR |= FLASH_CR_STRT;
        flash_ready();
        FLASH_CR &= ~FLASH_CR_PER;
        i = 0;
    }
    flash_ready();
    FLASH_CR |= FLASH_CR_PG;
    dfu_slot(i)[0] = mark;                  /* one 64-bit double word */
    dfu_slot(i)[1] = mark;
    flash_ready();
    FLASH_CR &= ~FLASH_CR_PG;
    FLASH_CR |= FLASH_CR_LOCK;
}

/* Called straight after reset, before the clocks change, so the ROM
   bootloader starts from the reset state it expects. */
static void jump_to_bootloader(void)
{
    uint32_t sp = REG(SYSMEM_BASE);
    uint32_t pc = REG(SYSMEM_BASE + 4u);

    RCC_APBENR2 |= 1u;                      /* SYSCFG clock */
    (void)RCC_APBENR2;
    SYSCFG_CFGR1 = (SYSCFG_CFGR1 & ~3u) | 1u; /* system memory at 0x0 */
    SCB_VTOR = SYSMEM_BASE;
    __asm volatile ("msr msp, %0\n\tbx %1" :: "r"(sp), "r"(pc) : "memory");
    for (;;) { }
}

/* ----------------------------------------------------------------- tests */

static void walk_chain(uint8_t *chain, uint32_t count)
{
    const uint8_t on = BRIGHTNESS;
    for (uint32_t i = 0; i < count; i++) {
        set(chain, i, on, 0, 0);  show(); delay_ms(300);
        set(chain, i, 0, on, 0);  show(); delay_ms(300);
        set(chain, i, 0, 0, on);  show(); delay_ms(300);
        set(chain, i, DIM, DIM, DIM); show(); delay_ms(150);
    }
}

static void test_walk(void)
{
    fill(0, 0, 0); show(); delay_ms(500);
    walk_chain(body, BODY_COUNT);
    walk_chain(tent, TENT_COUNT);
    delay_ms(1500);
}

static void test_solid(void)
{
    const uint8_t on = BRIGHTNESS;
    fill(on, 0, 0);  show(); delay_ms(1000);
    fill(0, on, 0);  show(); delay_ms(1000);
    fill(0, 0, on);  show(); delay_ms(1000);
    fill(on, on, on); show(); delay_ms(1000);
}

static void test_rainbow(uint32_t ms)
{
    uint8_t r, g, b;
    for (uint32_t t = 0; t < ms / 20u; t++) {
        for (uint32_t i = 0; i < BODY_COUNT; i++) {
            wheel((uint8_t)(t * 3 + i * 256u / BODY_COUNT), &r, &g, &b);
            set(body, i, scale(r, BRIGHTNESS), scale(g, BRIGHTNESS), scale(b, BRIGHTNESS));
        }
        for (uint32_t i = 0; i < TENT_COUNT; i++) {
            wheel((uint8_t)(t * 3 + i * 40u), &r, &g, &b);
            set(tent, i, scale(r, BRIGHTNESS), scale(g, BRIGHTNESS), scale(b, BRIGHTNESS));
        }
        show();
        delay_ms(19);
    }
}

#ifdef LED_CAL
/* Calibration build (.\build.ps1 -Cal): holds the tentacle LEDs at a colour
   written over SWD, raw with no gains, so a camera can compare them. */
volatile uint32_t cal_rgb;                  /* r | g << 8 | b << 16 */
volatile uint32_t cal_mask;                 /* bit i: tentacle LED i (U13 + i) lit */

static void calibrate(void)
{
    for (;;) {
        uint32_t c = cal_rgb, m = cal_mask;
        fill(0, 0, 0);
        for (uint32_t i = 0; i < TENT_COUNT; i++) {
            if (m & (1u << i)) {
                tent[i * 3 + 0] = (uint8_t)(c >> 8);    /* G */
                tent[i * 3 + 1] = (uint8_t)c;           /* R */
                tent[i * 3 + 2] = (uint8_t)(c >> 16);   /* B */
            }
        }
        show();
        delay_ms(5);
    }
}
#endif

int main(void)
{
    if (dfu_last_mark() == MARK_ARMED) {    /* replugged inside the window */
        dfu_mark(MARK_CLEAR);
        jump_to_bootloader();
    }

    clock_init();
    gpio_init();

    delay_ms(DFU_IGNORE_MS);                /* also lets the LEDs power up */
    dfu_mark(MARK_ARMED);
    fill(0, 0, DIM); show();                /* blue: unplug now for USB DFU */
    delay_ms(DFU_WINDOW_MS);
    dfu_mark(MARK_CLEAR);

#ifdef LED_CAL
    calibrate();
#endif

    for (;;) {
        test_walk();
        test_solid();
        test_rainbow(10000);
    }
}

/* --------------------------------------------------------------- startup */

extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss, _estack;

void Reset_Handler(void)
{
    uint32_t *src = &_sidata, *dst = &_sdata;
    while (dst < &_edata) *dst++ = *src++;  /* .data and .ramfunc */
    for (dst = &_sbss; dst < &_ebss; ) *dst++ = 0;
    main();
    for (;;) { }
}

static void Default_Handler(void) { for (;;) { } }

__attribute__((section(".isr_vector"), used))
static void (* const vectors[16])(void) = {
    (void (*)(void))&_estack,
    Reset_Handler,
    Default_Handler,    /* NMI */
    Default_Handler,    /* HardFault */
    0, 0, 0, 0, 0, 0, 0,
    Default_Handler,    /* SVCall */
    0, 0,
    Default_Handler,    /* PendSV */
    Default_Handler,    /* SysTick */
};
