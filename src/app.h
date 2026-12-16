#ifndef APP_H
#define APP_H

// What the files around the frame loop share. Only they include this.
#include "gfx.h"

extern bool capture_active(void); // CAVEDIVE_SHOT is set
extern bool run_may_save(void);   // neither CAVEDIVE_SHOT nor CAVEDIVE_CAMERA is set
extern bool capture_setup(void);  // applies the capture aids and CAVEDIVE_CAMERA; false if a value makes no sense
extern bool capture_frame(void);  // call after drawing and before the swap; true once the capture is written

extern void open_menu(menu_kind kind);

#endif // APP_H
