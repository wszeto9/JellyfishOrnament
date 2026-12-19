// Update mode: hands over to the USB bootloader that ST builds into the chip,
// so new code can be uploaded with only a USB cable.
//
// Two ways in:
//   - plug in, unplug within a second, plug back in
//   - the DFU command over USB (the settings page has a button for it)
// To leave without uploading, unplug and plug in again.
#pragma once

void updateModeTick();   // call from loop()
void enterUpdateMode();  // does not return
