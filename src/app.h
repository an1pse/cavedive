#ifndef APP_H
#define APP_H

// What the files around the frame loop share. Only they include this.
#include "gfx.h"
#include "sound.h"

extern int app_run(void);        // the whole program; returns the exit code
extern void in_hand_reset(void); // shows what is in hand at once, without the motion of a switch

extern void session_start(void);   // finds the save's path, then loads the save or starts a new game
extern void session_restart(void); // deletes the save and starts a new game; upload_world must follow
extern void save_game(void);
extern void save_settings(void); // only if they changed
extern void survival_update(float dt); // fuel and the dark meter, and losing
extern void session_hurt(void);        // a specter's hit
extern float session_flinch(void);     // what a hit a moment ago adds to the darkness effect
extern void upload_world(void);        // sends the whole world to the GPU, after it was replaced

extern void open_menu(menu_kind kind);
extern void drop_mouse_motion(void);
extern void pointer_update(void); // shows the mouse pointer while a menu is open; after event_poll

extern bool capture_active(void); // CAVEDIVE_SHOT is set
extern bool capture_hides_ui(void); // CAVEDIVE_NO_UI is set as well
extern bool capture_beam(void); // CAVEDIVE_BEAM is set as well
extern bool run_may_save(void);   // neither CAVEDIVE_SHOT nor CAVEDIVE_CAMERA is set
extern bool capture_setup(void);  // applies the capture aids and CAVEDIVE_CAMERA; false if a value makes no sense
extern bool capture_frame(void);  // call after drawing and before the swap; true once the capture is written

#endif // APP_H
