/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350 (from frank-diablo)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * USB_HID=OFF builds: native USB is the CDC console, there is no USB host.
 * Keys and the mouse then come only from the console (key / mouse
 * commands).
 */

#include <string.h>

#include "../drivers/usbhid/usbhid.h" /* not on the include path: its tusb_config.h is the host one */

void usbhid_init(void) {}
void usbhid_task(void) {}
int usbhid_keyboard_connected(void) { return 0; }
int usbhid_mouse_connected(void) { return 0; }
void usbhid_get_keyboard_state(usbhid_keyboard_state_t *state) { memset(state, 0, sizeof(*state)); }
void usbhid_get_mouse_state(usbhid_mouse_state_t *state) { memset(state, 0, sizeof(*state)); }
int usbhid_get_key_action(uint8_t *keycode, int *down) {
    (void)keycode;
    (void)down;
    return 0;
}
