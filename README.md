# JellyfishOrnament

Holiday gifts!

A jellyfish-shaped circuit board with 13 colour LEDs. It plugs into any USB-C port or charger and plays a light pattern. You can design your own pattern in the browser, or change the code.

**[Open the settings page](https://wszeto9.github.io/JellyfishOrnament/)**

## Change the lights

You need Chrome or Edge on a computer, and a USB-C cable that carries data (some only charge).

1. Plug the ornament into the computer.
2. Open the [settings page](https://wszeto9.github.io/JellyfishOrnament/) in Chrome or Edge.
3. Press **Connect** and pick the ornament from the list. It is called "Jellyfish Ornament" (older ornaments may show "GENERIC_C071G8UX CDC in FS Mode").
4. Pick a pattern and colours, or edit the keyframes. The ornament follows along as you go.
5. Press **Save to ornament** to keep it. After that it plays your pattern anywhere, with no computer.

**Restore original pattern**, under "Files, code and updates", undoes all of it.

A pattern is a list of up to 64 keyframes. Each keyframe is a colour for every light, plus how long to take to reach the next one.

## Change the code

The code is an Arduino sketch in `firmware/jellyfish`.

### Set up once

1. Install the [Arduino IDE](https://www.arduino.cc/en/software) and [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html). The second one does the uploading.
2. In the Arduino IDE, open **File > Preferences** and add this to "Additional boards manager URLs":
   `https://github.com/stm32duino/BoardManagerFiles/raw/main/package_stmicroelectronics_index.json`
3. In **Tools > Board > Boards Manager**, install **STM32 MCU based boards**, version 2.12.0 or newer (the prebuilt file was built with 3.1.0). The USB name comes from `firmware/jellyfish/build_opt.h`.
4. Open `firmware/jellyfish/jellyfish.ino` and set these in the **Tools** menu:

| Setting | Value |
|---|---|
| Board | Generic STM32C0 series |
| Board part number | Generic C071G8Ux |
| USB support | CDC (generic 'Serial' supersede U(S)ART) |
| Upload method | STM32CubeProgrammer (DFU) |

### Upload

1. Put the ornament in **update mode**: plug it in, unplug it within a second, and plug it back in. The lights stay off.
2. Press **Upload**.

The settings page also has a **Start update mode** button. To leave update mode without uploading, unplug the ornament and plug it in again.

If the ornament ever seems dead, it is probably in update mode. Unplug it, wait a moment, and plug it in again.

To go back to the original code, put the ornament in update mode and use STM32CubeProgrammer (USB) to write `firmware/jellyfish-prebuilt.bin` to address `0x08000000`.

### Install firmware from the settings page

The settings page can also install firmware, under **Files, code and updates > Advanced: install firmware**: the latest `jellyfish-prebuilt.bin` from GitHub, or a `.bin` you built. The saved pattern stays. It works in Chrome or Edge on a computer or an Android phone.

**Windows needs the WinUSB driver for this.** In update mode the ornament shows up as "DFU in FS Mode", and Chrome can only use it if Windows has given it the WinUSB driver. If ST's tools are installed, Windows usually gives it their own driver instead, and the page then says it couldn't open the ornament. To fix it:

1. Put the ornament in update mode.
2. Run [Zadig](https://zadig.akeo.ie/). In **Options**, tick **List All Devices**.
3. Pick **DFU in FS Mode**, choose **WinUSB**, and press **Replace Driver** (or **Install Driver**).

You only need to do this once per computer. STM32CubeProgrammer may stop seeing the ornament over USB afterwards; this hasn't been tested. Android and the normal USB connection (Connect on the settings page) don't need any of this.

### Where things are

| File | What it does |
|---|---|
| `jellyfish.ino` | Start here. Has an example of animating in code instead of keyframes. |
| `DefaultPattern.h` | The original pattern. The settings page can write this file for you. |
| `Leds.h`, `Leds.cpp` | LED numbering, brightness and current limit |
| `sk6812.S` | Sends colours to the LEDs with exact timing |
| `Keyframes.h`, `Keyframes.cpp` | Plays a pattern |
| `SerialLink.cpp` | The USB commands below |
| `Settings.cpp`, `Flash.cpp` | Saves the pattern on the chip |
| `UpdateMode.cpp` | Gets into update mode. Keep `updateModeTick()` in `loop()`, or the plug-unplug trick stops working. |

`docs/index.html` is the whole [settings page](https://wszeto9.github.io/JellyfishOrnament/): one file, with no libraries or build step. You can also open your own copy straight from disk, and it works offline. `firmware/led_test` is the test program for newly built boards.

## USB commands

You can also control it from a serial terminal or your own script. Send one command per line. Every reply ends with a line starting `OK` or `ERR`.

| Command | What it does |
|---|---|
| `INFO` | Reports the number of LEDs and keyframes, brightness, speed, and whether a pattern is saved |
| `GET` | Lists the pattern as `K` lines |
| `BEGIN n`, then `n` `K` lines, then `END` | Replaces the pattern and plays it |
| `K ms blend colours` | One keyframe. `blend` is 0 steady, 1 smooth, 2 jump. `colours` is 13 `RRGGBB` values with no spaces: 8 head LEDs (U5 to U12), then 5 tail LEDs (U13 to U17). |
| `SHOW colours` | Freezes on one set of colours |
| `PLAY` | Plays the pattern from the start |
| `TIME` | Reports how far into the loop it is, in ms |
| `BRIGHT n` | Brightness, 0 to 255 |
| `SPEED n` | Speed in percent, 10 to 400 |
| `SAVE` | Keeps the pattern, brightness and speed after unplugging |
| `RESET` | Erases what was saved and plays the original pattern |
| `DFU` | Starts update mode |

## Building your own board

The KiCad files are in this folder. U3 must be the **STM32C071G8U6**, not the similar STM32C071G8U6**N**. The N version takes power for its USB pins from pin 17, which this board leaves unconnected, so USB isn't expected to work with it.

### Interactive BOM

[`bom/ibom.html`](bom/ibom.html) is an [interactive BOM](https://github.com/openscopeproject/InteractiveHtmlBom) for assembling the board by hand. Download it and open it in any browser; it works offline. Click a part in the list to see where it goes on the board, or click the board to find the part. The list shows each part's value, footprint and LCSC number, with checkboxes to tick off parts as you source and place them.

To make a new one after changing the board, run the Interactive HTML BOM plugin in the KiCad PCB editor. It reads its settings from `ibom.config.ini` and writes to `bom/ibom.html`.

### Known issue: rim LED ground

The six LEDs around the rim of the head (U5 to U10) get their ground through one thin trace on the back of the board. On two boards it seems to have failed next to the USB connector: the rim LEDs showed wrong colours, or the whole head stopped following the pattern. [`known-issues/`](known-issues/README.md) has the symptoms, how to check a board, and a repair.

## License

MIT, with one added condition: the files may not be used to train or fine-tune AI or machine learning models, or be put in a dataset for that, without written permission. See [LICENSE](LICENSE).
