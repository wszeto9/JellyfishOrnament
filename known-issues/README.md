# Known issue: rim LED ground

The six LEDs around the rim of the head (U5 to U10) get their ground through one thin trace on the back of the board. On two boards that trace seems to have failed next to the USB connector, and the head LEDs showed wrong colours.

This was worked out on 2026-12-21 from webcam photos, USB commands and the layout. Nobody has checked it with a meter yet, so treat the cause as likely, not proven.

## The weak spot

![The ground arc on the back of the head](rim-ground.png)

- The trace is a 0.2 mm arc on the back copper (`B.Cu`, net `GND`), centred on (130.7, 68.6) with a radius of 12.56 mm. In KiCad it is a graphic arc, not a track.
- It gets ground from the USB connector's two shield pads at the top.
- The left arm runs from the left shield pad to U7, then U6, then U5. The right arm runs from the right shield pad to U8, then U9, then U10. Each LED and its capacitor join the arc through one via.
- Neither arm has a second connection to ground. A break near a shield pad cuts off all three LEDs on that side.
- The board is 0.3 mm thick and hangs from its USB plug. The board bending there may be why the trace fails, but that is a guess.

U11, U12 and the tail LEDs get ground another way and were fine on both boards.

It is not the firmware. Board 1's chip held exactly `firmware/jellyfish-prebuilt.bin`, and the source compiles to the same file apart from a path string from the compiler. Board 2 was not read back, but it answered every USB command correctly.

## What it looks like

### Trace broken: board 1 (left arm)

The whole head showed bright, fixed, wrong colours and ignored the pattern. The tail worked.

- U5, U6 and U7 had no ground, so their current went out through the data line into the chip's pin (PB8). They lit, but could not read data.
- No data got past them, so U8 to U12 kept whatever colours they last had.
- In update mode the chip stops driving the data line. U5, U6 and U7 then went dark, and U8 to U12 stayed lit. They came back when the firmware started again.

![Board 1 with the firmware running and in update mode](board1-update-mode-test.png)

Don't leave a board running like this. The chip's pin and U5's input are carrying current they are not meant to carry.

### Trace resistive: board 2 (right arm)

Every LED worked when lit alone. U8, U9 and U10 turned yellow, pink or red when they were asked for something bright, because blue and green drop out first as the voltage sags.

![Board 2 asked for white on the left rim, the right rim, and the whole head](board2-white-test.png)

| LEDs asked for full white | Blue ÷ red in the photo |
|---|---|
| U5, U6, U7, alone or together | 1.5 to 1.6 |
| U8 alone | 1.2 |
| U9 or U10 alone | 0.9 |
| U8, U9 and U10 together | 0.4 to 0.85 |

In that board's own pattern, U9 and U10 looked redder and dimmer than U7 and U6, which were sent the same colours.

## Check a board

### Over USB

Use a serial terminal and the [USB commands](../README.md#usb-commands). Nothing here is saved; unplug and plug in again to get the pattern back.

1. Send `BRIGHT 255`.
2. Light the left rim white:
   `SHOW ffffffffffffffffff000000000000000000000000000000000000000000000000000000000000`
3. Light the right rim white:
   `SHOW 000000000000000000ffffffffffffffffff000000000000000000000000000000000000000000`
4. Both sides should be the same white. A side that is yellow, pink or red has a poor ground.
5. If the head ignores commands altogether, send `DFU` while it is lit. LEDs with a good ground should keep their colours in update mode. Rim LEDs that go dark have lost their ground.

### With a meter

With the board unplugged, measure from the USB shell to the ground side of each rim capacitor. It should read well under 1 Ω.

| Side | Capacitors (next to) |
|---|---|
| Left | C13 (U7), C11 (U6), C15 (U5) |
| Right | C1 (U8), C12 (U9), C14 (U10) |

## Fix a board

Solder a thin wire from the USB shield pad on the bad side to the ground via of the first LED on that arm: U7's via at (123.25, 58.45) on the left, U8's via at (138.88, 58.98) on the right. This hasn't been tried yet.

## Fix the design

Not done yet. Ideas for the next version of the board:

- Connect the free end of each arm, near U5 and U10, to the main ground, so each side has two feeds.
- Make the arc wider than 0.2 mm.
