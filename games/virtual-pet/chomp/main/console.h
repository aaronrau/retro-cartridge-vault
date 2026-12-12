// USB serial test console (say / press / release / level / state).
#pragma once
#include <stdbool.h>

void console_start(void);
/** True while the "press" console command holds the virtual talk button. */
bool console_virtual_press(void);
/** The voice task reports the idle mic level here (dBFS). */
void console_report_mic_db(float db);
