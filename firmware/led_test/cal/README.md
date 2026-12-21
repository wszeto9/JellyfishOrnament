# LED brightness calibration

Scripts used on 2026-12-18 to set U16's trim (`tent_trim` in `../main.c`) so that its light is halfway between U15 and U17 at full brightness. Windows PowerShell 5.1, STM32CubeIDE (bundled GCC and STM32_Programmer_CLI), an ST-Link on SWD, and a webcam.

## Setup

1. Power the board from USB-C and connect the ST-Link (SWDIO to TP1, SWCLK to TP2, GND).
2. Darken the room. Turn off any flashlight.
3. Lay **four layers** of plain white paper flat over the tentacles. One layer still clips U15 at full brightness, even at the webcam's shortest exposure.
4. Point the webcam at the paper. Keep the board, paper and camera still for the whole run.

## Run

```powershell
.\match_u16.ps1 -Flash
```

This flashes the calibration build, photographs the LEDs, and prints a new `U16` row for `tent_trim`. Paste it into `main.c`, then flash the normal test:

```powershell
..\build.ps1 -Flash
```

Photos go to `runs\match_<date>_<time>\`.

## Method

The webcam is not linear and its exposure can only be locked at 2⁻⁸ s. So the script never compares readings across levels. It only looks for two photos that contain the same light:

- **A:** U15 + U17, both at 255.
- **B:** U14 + U16 together, at levels from 128 to 224.

Each pair is one EC20 plus one LED two places along, at the same spacing. Light adds, so when B matches A, U14 and U16 are each at the average of U15 and U17. For each colour, the script fits a power law through all B points and solves for A, so one noisy frame doesn't decide the answer.

Result on 2026-12-18 (photos in `runs\match_20261218\`):

| | R | G | B |
|---|---|---|---|
| In firmware (interpolated by hand) | 169 | 176 | 166 |
| `match_u16.ps1` fit | 170 | 178 | 167 |

The two agree to within 1–2 counts, about 1% in light, which is inside the measurement noise. The scatter of the fit was 5% for red, 2% for green and 1% for blue.

To re-run only the analysis on saved photos:

```powershell
.\match_u16.ps1 -Analyze .\runs\match_20261218
```

If the spot finder picks up some other light in the room, pass the box yourself with `-Roi x,y,w,h`.

## What was learned

- The SK6805-EC14 (U17) gives roughly **10%** of the light of an SK6812-EC20 at full brightness.
- The EC20s behave like a built-in gamma of about 1.7, and the SK6805 is close to linear. So:
  - U16's trim holds its ratio to U15 at every brightness.
  - The U15:U17 ratio changes with brightness, so U16 is exactly halfway only at full.
- Readings on directly viewed LEDs clip, and the glow around an LED depends on what is nearby. Use paper.

## Colour at low levels (2026-12-20)

`lowlevel.ps1` drives the normal jellyfish firmware over USB serial (no ST-Link) and photographs the 12 EC20s, or U17 alone with `-U17`, one colour per state. Cover the ornament with a sheet of white paper: seen directly, the LEDs clip even at level 2. `-Exposures 0` uses auto exposure, which suits comparing colours by eye across levels.

Palette colours were shown with their brightest channel at 128 down to 2 and compared side by side. Hues hold down to about 8. Below that they drift: orange goes red first (its green fades faster), cyan and light blue go bluer, and at 2 most colours are wrong. Pink and purple hold best. So `Leds.cpp` raises a light whose brightest channel would come out between 1 and `MIN_LEVEL` up to `MIN_LEVEL`, keeping its colour, and only 0 is off; the settings page's preview does the same. `MIN_LEVEL` is 4 for now (dimmer, but orange leans red there); 8 holds every palette colour. Turning those lights off instead made patterns blink oddly as lights dropped out.

Switching fast between 0 and a minimum level, to make the levels in between, flickers visibly at 333 Hz to 1 kHz, with regular or random timing: see `firmware/dither_test/dither_test.ino`. `burst.ps1` takes timed photo bursts for tests like that, but the webcam's exposure hides this flicker, so judge it by eye.

This webcam's exposure steps and tone curve are not linear, so `lowlevel_curve.ps1` (absolute response curves) gives numbers that are mostly the camera; use the side-by-side colour photos instead.

## Files

| File | Purpose |
|---|---|
| `match_u16.ps1` | Full U16 measurement, prints the trim row. |
| `calcap.ps1` | Takes one photo per state (`name,mask,rgb` CSV) with exposure and white balance locked, setting each state over SWD. Reads the `cal_mask` / `cal_rgb` addresses from `../build/led_cal.elf`. |
| `blob.ps1` | Sums light in a box after dark subtraction, finds spots (`-Find`), and counts clipped pixels. |
| `snap.ps1` | Takes plain webcam stills (auto exposure). |
| `runs\match_20261218\` | The 2026-12-18 photos and `states.csv`, the list of LED states used. |

In a state, `mask` bit *i* lights U13+*i* (4 = U15, 8 = U16, 16 = U17). `rgb` is `0xBBGGRR` in raw PWM values, with no trim.
