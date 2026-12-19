// Saves the pattern, brightness and speed in the chip's flash, so they are
// still there after unplugging.
#pragma once

void settingsLoad();        // on power-up; falls back to DefaultPattern.h
const char *settingsSave(); // returns nullptr, or why it failed
const char *settingsErase();
bool settingsAreSaved();    // is there anything saved?
