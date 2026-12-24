#include <stdio.h>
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
    case ACT_SAVE_SETTINGS:
        save_settings();
        return; // back on the pause menu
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

#define DEBUG_CREDITS 5000

// The play session's aid. Whatever it does, the state can still be saved (game_valid).
static void debug_key(SDL_Scancode key) {
    if (!debug_enabled()) return;
    switch (key) {
    case SDL_SCANCODE_K:
        if (!specter_debug_place(player.position, camera.front))
            fprintf(stderr, "K: no free dark cell with room for a body is 12 steps away\n");
        break;
    case SDL_SCANCODE_B: game.has_blade = true; break;
    case SDL_SCANCODE_C: game.credits += DEBUG_CREDITS; break;
    case SDL_SCANCODE_T:
        game.stake = game.stake == 100 ? 0 : 100;
        game.machine_owned = game.stake == 100;
        break;
    default: break;
    }
}

// The pointer starts on the selected row, so that a hand still on the mouse doesn't select another before Enter.
// Captures must not depend on the mouse, so they never show it.
extern void pointer_update(void) {
    const bool shown = menu.open != MENU_NONE;
    if (capture_active() || shown == window_pointer_shown()) return;
    if (shown) {
        int px_w, px_h;
        window_pixel_size(&px_w, &px_h);
        window_show_pointer(menu_spot(&menu, &game, px_w, px_h));
    } else {
        window_hide_pointer();
    }
}

extern void on_pointer_moved(vec2s at, bool held) {
    int px_w, px_h;
    window_pixel_size(&px_w, &px_h);
    menu_point(&menu, &game, at, held, px_w, px_h);
}

extern void on_pointer_clicked(vec2s at, bool again) {
    int px_w, px_h;
    window_pixel_size(&px_w, &px_h);
    menu_act(menu_click(&menu, &game, at, again, px_w, px_h));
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
    case SDL_SCANCODE_LSHIFT: player_crouch_pressed(); break;
    case SDL_SCANCODE_F: player_toggle_flying(); break;
    default: debug_key(key); break;
    }
}

// Nobody is watching the fuel while another window has the focus. Captures go on: they must not depend on focus.
extern void on_focus_lost(void) {
    audio_fade_to(0.0f, 0.2f); // no cave humming behind other apps
    if (menu.open == MENU_NONE && !capture_active()) open_menu(MENU_PAUSE);
}
