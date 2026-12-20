#include "app.h"

extern void drop_mouse_motion(void) {
    camera.mouse_dx = camera.mouse_dy = 0.0f;
}

extern void open_menu(menu_kind kind) {
    edit_cancel_dig();
    menu_open(&menu, kind, &game);
}

// Everything that the menus ask for, beyond buying and selling.
static void menu_act(menu_action action) {
    switch (action) {
    case ACT_NONE:
        return;
    case ACT_SAVE_QUIT:
        window_request_close(); // closing saves
        return; // the screen stays up for the last frame
    case ACT_NEW_GAME:
        session_restart();
        in_hand_reset();
        upload_world();
        break;
    case ACT_CLOSE:
        if (menu.open == MENU_MACHINE) save_game();
        break;
    }
    menu.open = MENU_NONE;
    drop_mouse_motion(); // what arrived this frame, before the key that closed the menu
}

// What is in hand decides what can be dug, so a switch ends the dig in progress. Keeping the same item doesn't.
static void hold(held_item item) {
    if (item != game.held && game_select(&game, item)) edit_cancel_dig();
}

extern void on_mouse_wheel(float y) {
    (void)y; // both directions go on to the next item
    if (menu.open != MENU_NONE) return;
    held_item before = game.held;
    game_toggle_held(&game);
    if (game.held != before) edit_cancel_dig();
}

extern void on_key_down(SDL_Scancode key) {
    if (menu.open != MENU_NONE) {
        menu_act(menu_key(&menu, &game, key));
        return;
    }
    switch (key) {
    case SDL_SCANCODE_ESCAPE: open_menu(MENU_PAUSE); break;
    case SDL_SCANCODE_E: if (edit_aims_at_machine()) open_menu(MENU_MACHINE); break;
    case SDL_SCANCODE_1: hold(HELD_TOOL); break;
    case SDL_SCANCODE_2: hold(HELD_LAMP); break;
    case SDL_SCANCODE_3: hold(HELD_LADDER); break;
    case SDL_SCANCODE_4: hold(HELD_BEACON); break;
    case SDL_SCANCODE_F: player_toggle_flying(); break;
    default: break;
    }
}

// Nobody is watching the fuel while another window has the focus. Captures go on: they must not depend on focus.
extern void on_focus_lost(void) {
    audio_fade_to(0.0f, 0.2f); // no cave humming behind other apps
    if (menu.open == MENU_NONE && !capture_active()) open_menu(MENU_PAUSE);
}
