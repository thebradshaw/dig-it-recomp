#include "host.h"
void audio_init(void) {}
void audio_call(void) { if (R.si == 0x12 || R.si == 0x13 || R.si == 0x14) R.ax = 1; else if (R.si == 0x16) R.ax = 0; }
