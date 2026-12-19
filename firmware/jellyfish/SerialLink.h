// Commands over USB serial. One per line; every reply ends with a line that
// starts with OK or ERR. The full list is in README.md.
#pragma once

void serialTick();  // call from loop()
