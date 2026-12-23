/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The board's settings (F12 in a mission: RA/conquer.cpp Keyboard_Process;
 * in the main menu: RA/menus.cpp)
 * as one of the game's own dialogs, after its Game Controls dialog
 * (RA/gamedlg.cpp): the dialog box, the gradient font, its sliders and
 * buttons, its message boxes. The mouse works it, and the keyboard as in
 * the game's dialogs: Up/Down pick a control, Left/Right move a slider,
 * Enter presses a button, Esc closes.
 *
 * The values are FRANK/ui/ra_cfg.h's (frank-redalert.ini on the card): the
 * volume and the mouse apply at once, Save writes them.
 */

#include "function.h"
#include "frank_board.h"
#include "ra_cfg.h"

enum {
    BUTTON_SOUND = 100,
    BUTTON_VOLUME,
    BUTTON_MOUSE,
    BUTTON_INVERT,
    BUTTON_SWAP,
    BUTTON_SHAKE,
    BUTTON_SMOOTH,
    BUTTON_FPS,
    BUTTON_SAVE,
    BUTTON_RESTART,
    BUTTON_OK,
    BUTTON_COUNT,
    BUTTON_FIRST = BUTTON_SOUND,
};

#define MOUSE_MIN 2 /* ra_cfg.mouse_speed in tenths: 0.2x .. 4.0x */
#define MOUSE_MAX 40
#define CUR_VOLUME (BUTTON_VOLUME - BUTTON_FIRST)
#define CUR_MOUSE (BUTTON_MOUSE - BUTTON_FIRST)

static void sound_text(char *buf, size_t n)
{
    snprintf(buf, n, "Sound Output: %s", !Frank_Audio_Has_I2S() ? "HDMI (no DAC on this board)"
                                         : Frank_Audio_Output() == RA_SOUND_I2S ? "I2S DAC" : "HDMI");
}

static void toggle_text(char *buf, size_t n, const char *what, int on) { snprintf(buf, n, "%s: %s", what, on ? "On" : "Off"); }

void Frank_Settings_Dialog(bool menu) /* menu: over the main menu, no game behind it */
{
    /* the dialog's layout, in the game's way (low-res units * RESFACTOR) */
    const int d_dialog_w = 232 * RESFACTOR;
    const int d_dialog_h = 182 * RESFACTOR;
    const int d_dialog_x = (SeenBuff.Get_Width() - d_dialog_w) / 2;
    const int d_dialog_y = (SeenBuff.Get_Height() - d_dialog_h) / 2;
    const int d_dialog_cx = d_dialog_x + d_dialog_w / 2;
    const int d_top_margin = 25 * RESFACTOR;
    const int d_txt6_h = 6 * RESFACTOR + 1;
    const int d_margin1 = 5 * RESFACTOR;
    const int d_slider_w = d_dialog_w - 34 * RESFACTOR;
    const int d_slider_h = 6 * RESFACTOR;
    const int d_slider_x = d_dialog_x + 17 * RESFACTOR;
    const int d_toggle_w = d_dialog_w - 40 * RESFACTOR;
    const int d_toggle_h = 9 * RESFACTOR;
    const int d_toggle_x = d_dialog_x + 20 * RESFACTOR;
    const int d_half_w = (d_toggle_w - d_margin1) / 2; /* two to a row */
    const int d_half_x = d_toggle_x + d_toggle_w - d_half_w;
    const int d_sound_y = d_dialog_y + d_top_margin;
    const int d_volume_y = d_sound_y + d_toggle_h + d_margin1 * 2 + d_txt6_h;
    const int d_mouse_y = d_volume_y + d_slider_h + d_txt6_h + d_margin1 * 2 + d_txt6_h;
    const int d_invert_y = d_mouse_y + d_slider_h + d_txt6_h + d_margin1 * 2;
    const int d_smooth_y = d_invert_y + d_toggle_h + d_margin1;
    const int d_fps_y = d_smooth_y + d_toggle_h + d_margin1;
    const int d_info_y = d_fps_y + d_toggle_h + d_margin1 * 2;
    const int d_button_h = 9 * RESFACTOR;
    const int d_button_w = 56 * RESFACTOR;
    const int d_button_y = d_dialog_y + d_dialog_h - d_button_h - d_margin1 - 4 * RESFACTOR;

    RemapControlType *scheme = GadgetClass::Get_Color_Scheme();
    Set_Logic_Page(SeenBuff);

    static char sound_label[48], invert_text[40], swap_text[40], shake_text[40], smooth_text[40], fps_text[40];
    sound_text(sound_label, sizeof(sound_label));
    toggle_text(invert_text, sizeof(invert_text), "Invert Mouse Y", ra_cfg.mouse_invert);
    toggle_text(swap_text, sizeof(swap_text), "Swap Buttons", ra_cfg.mouse_swap);
    toggle_text(shake_text, sizeof(shake_text), "Screen Shake", ra_cfg.shake);

    toggle_text(smooth_text, sizeof(smooth_text), "Smooth Motion", ra_cfg.smooth);
    toggle_text(fps_text, sizeof(fps_text), "Show FPS", ra_cfg.show_fps);

    TextButtonClass sound(BUTTON_SOUND, sound_label, TPF_BUTTON, d_toggle_x, d_sound_y, d_toggle_w, d_toggle_h);
    SliderClass volume(BUTTON_VOLUME, d_slider_x, d_volume_y, d_slider_w, d_slider_h, true);
    SliderClass mouse(BUTTON_MOUSE, d_slider_x, d_mouse_y, d_slider_w, d_slider_h, true);
    TextButtonClass invert(BUTTON_INVERT, invert_text, TPF_BUTTON, d_toggle_x, d_invert_y, d_half_w, d_toggle_h);
    TextButtonClass swap(BUTTON_SWAP, swap_text, TPF_BUTTON, d_half_x, d_invert_y, d_half_w, d_toggle_h);
    TextButtonClass shake(BUTTON_SHAKE, shake_text, TPF_BUTTON, d_toggle_x, d_smooth_y, d_half_w, d_toggle_h);
    TextButtonClass smooth(BUTTON_SMOOTH, smooth_text, TPF_BUTTON, d_half_x, d_smooth_y, d_half_w, d_toggle_h);
    TextButtonClass fps(BUTTON_FPS, fps_text, TPF_BUTTON, d_toggle_x, d_fps_y, d_half_w, d_toggle_h);
    TextButtonClass save(BUTTON_SAVE, "Save", TPF_BUTTON, d_dialog_x + 14 * RESFACTOR, d_button_y, d_button_w, d_button_h);
    TextButtonClass restart(BUTTON_RESTART, "Restart", TPF_BUTTON, d_dialog_cx - d_button_w / 2, d_button_y, d_button_w,
                            d_button_h);
    TextButtonClass okbtn(BUTTON_OK, TXT_OK, TPF_BUTTON, d_dialog_x + d_dialog_w - 14 * RESFACTOR - d_button_w,
                          d_button_y, d_button_w, d_button_h);

    GadgetClass *commands = &okbtn;
    sound.Add_Tail(*commands);
    volume.Add_Tail(*commands);
    mouse.Add_Tail(*commands);
    invert.Add_Tail(*commands);
    swap.Add_Tail(*commands);
    shake.Add_Tail(*commands);
    smooth.Add_Tail(*commands);
    fps.Add_Tail(*commands);
    save.Add_Tail(*commands);
    restart.Add_Tail(*commands);

    /* a slider's thumb ranges over 0 .. maximum-1 */
    volume.Set_Maximum(17);
    volume.Set_Thumb_Size(1);
    volume.Set_Value(ra_cfg.volume);
    mouse.Set_Maximum(MOUSE_MAX - MOUSE_MIN + 1);
    mouse.Set_Thumb_Size(1);
    mouse.Set_Value(ra_cfg.mouse_speed - MOUSE_MIN);

    TextButtonClass *buttons[BUTTON_COUNT - BUTTON_FIRST] = {&sound, NULL, NULL, &invert, &swap, &shake, &smooth, &fps, &save, &restart, &okbtn};
    int curbutton = BUTTON_OK - BUTTON_FIRST;
    okbtn.Turn_On();

    bool process = true, display = true, refresh = true;
    while (process) {
        /* the game stays paused in a single player game, runs on in a
         * multiplayer one (the game's own dialogs do the same) */
        if (menu || Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) {
            Call_Back();
        } else if (Main_Loop()) {
            process = false;
        }

#ifdef WIN32
        if (AllSurfaces.SurfacesRestored) {
            AllSurfaces.SurfacesRestored = FALSE;
            display = true;
        }
#endif
        if (display) {
            Hide_Mouse();
            if (menu) {
                Load_Title_Page(true);
                CCPalette.Set();
            } else {
                Map.Flag_To_Redraw(true);
                Map.Render();
            }
            Dialog_Box(d_dialog_x, d_dialog_y, d_dialog_w, d_dialog_h);
            Draw_Caption("Board Settings", d_dialog_x, d_dialog_y, d_dialog_w);
            Show_Mouse();
            display = false;
            refresh = true;
        }

        if (refresh) {
            Hide_Mouse();
            char buf[96];
            /* the slider labels (bright when picked), the values right of them */
            TextPrintType style = (TextPrintType)(TPF_TEXT | (curbutton == CUR_VOLUME ? TPF_BRIGHT_COLOR : 0));
            Fancy_Text_Print("Volume", d_slider_x, d_volume_y - d_txt6_h, scheme, TBLACK, style);
            snprintf(buf, sizeof(buf), ra_cfg.volume ? "%d" : "Off", ra_cfg.volume);
            /* the value in a list box's black well (the dialog's art is no plain colour) */
            Draw_Box(d_slider_x + d_slider_w - 32 * RESFACTOR, d_volume_y - d_txt6_h - RESFACTOR, 32 * RESFACTOR,
                     d_txt6_h + RESFACTOR, BOXSTYLE_BOX, true);
            Fancy_Text_Print(buf, d_slider_x + d_slider_w - 2 * RESFACTOR, d_volume_y - d_txt6_h, scheme, TBLACK,
                             TPF_TEXT | TPF_RIGHT);
            Fancy_Text_Print("Quiet", d_slider_x, d_volume_y + d_slider_h + RESFACTOR, scheme, TBLACK, TPF_TEXT);
            Fancy_Text_Print("Loud", d_slider_x + d_slider_w, d_volume_y + d_slider_h + RESFACTOR, scheme, TBLACK,
                             TPF_TEXT | TPF_RIGHT);

            style = (TextPrintType)(TPF_TEXT | (curbutton == CUR_MOUSE ? TPF_BRIGHT_COLOR : 0));
            Fancy_Text_Print("Mouse Speed", d_slider_x, d_mouse_y - d_txt6_h, scheme, TBLACK, style);
            snprintf(buf, sizeof(buf), "%d.%dx", ra_cfg.mouse_speed / 10, ra_cfg.mouse_speed % 10);
            /* the value in a list box's black well (the dialog's art is no plain colour) */
            Draw_Box(d_slider_x + d_slider_w - 32 * RESFACTOR, d_mouse_y - d_txt6_h - RESFACTOR, 32 * RESFACTOR,
                     d_txt6_h + RESFACTOR, BOXSTYLE_BOX, true);
            Fancy_Text_Print(buf, d_slider_x + d_slider_w - 2 * RESFACTOR, d_mouse_y - d_txt6_h, scheme, TBLACK,
                             TPF_TEXT | TPF_RIGHT);
            Fancy_Text_Print(TXT_SLOWER, d_slider_x, d_mouse_y + d_slider_h + RESFACTOR, scheme, TBLACK, TPF_TEXT);
            Fancy_Text_Print(TXT_FASTER, d_slider_x + d_slider_w, d_mouse_y + d_slider_h + RESFACTOR, scheme, TBLACK,
                             TPF_TEXT | TPF_RIGHT);

            /* what the board is */
            unsigned cpu, psram, flash;
            Frank_Board_Clocks(&cpu, &psram, &flash);
            if (cpu)
                snprintf(buf, sizeof(buf), "%s, CPU %u MHz, PSRAM %u MHz, frank-redalert %s", Frank_Board_Label(), cpu,
                         psram, Frank_Version());
            else
                snprintf(buf, sizeof(buf), "%s", Frank_Board_Label());
            Fancy_Text_Print(buf, d_dialog_cx, d_info_y, scheme, TBLACK, TPF_TEXT | TPF_CENTER);

            commands->Draw_All();
            Show_Mouse();
            refresh = false;
        }

        KeyNumType input = commands->Input();
        int pressed = -1;
        switch (input) {
        case (BUTTON_VOLUME | KN_BUTTON):
            curbutton = CUR_VOLUME;
            ra_cfg.volume = volume.Get_Value();
            refresh = true;
            break;
        case (BUTTON_MOUSE | KN_BUTTON):
            curbutton = CUR_MOUSE;
            ra_cfg.mouse_speed = mouse.Get_Value() + MOUSE_MIN;
            refresh = true;
            break;
        case (BUTTON_SOUND | KN_BUTTON):
        case (BUTTON_INVERT | KN_BUTTON):
        case (BUTTON_SWAP | KN_BUTTON):
        case (BUTTON_SHAKE | KN_BUTTON):
        case (BUTTON_SMOOTH | KN_BUTTON):
        case (BUTTON_FPS | KN_BUTTON):
        case (BUTTON_SAVE | KN_BUTTON):
        case (BUTTON_RESTART | KN_BUTTON):
        case (BUTTON_OK | KN_BUTTON):
            pressed = (input & ~KN_BUTTON) - BUTTON_FIRST;
            break;
        case KN_ESC:
        case KN_F12:
            process = false;
            break;
        case KN_UP:
        case KN_DOWN:
            if (buttons[curbutton]) {
                buttons[curbutton]->Turn_Off();
                buttons[curbutton]->Flag_To_Redraw();
            }
            curbutton = (curbutton + (input == KN_UP ? BUTTON_COUNT - BUTTON_FIRST - 1 : 1)) % (BUTTON_COUNT - BUTTON_FIRST);
            if (buttons[curbutton]) {
                buttons[curbutton]->Turn_On();
                buttons[curbutton]->Flag_To_Redraw();
            }
            refresh = true;
            break;
        case KN_LEFT:
        case KN_RIGHT:
            if (curbutton == CUR_VOLUME) {
                volume.Bump(input == KN_LEFT);
                ra_cfg.volume = volume.Get_Value();
            } else if (curbutton == CUR_MOUSE) {
                mouse.Bump(input == KN_LEFT);
                ra_cfg.mouse_speed = mouse.Get_Value() + MOUSE_MIN;
            } else if (curbutton >= BUTTON_SAVE - BUTTON_FIRST) { /* along the bottom row */
                buttons[curbutton]->Turn_Off();
                buttons[curbutton]->Flag_To_Redraw();
                const int lo = BUTTON_SAVE - BUTTON_FIRST, hi = BUTTON_OK - BUTTON_FIRST;
                curbutton += input == KN_LEFT ? -1 : 1;
                if (curbutton < lo) curbutton = hi;
                if (curbutton > hi) curbutton = lo;
                buttons[curbutton]->Turn_On();
                buttons[curbutton]->Flag_To_Redraw();
            }
            refresh = true;
            break;
        case KN_RETURN:
            if (buttons[curbutton]) pressed = curbutton;
            break;
        default:
            break;
        }

        switch (pressed + BUTTON_FIRST) {
        case BUTTON_SOUND: /* HDMI or the board's DAC, from now on */
            ra_cfg.sound_out = Frank_Audio_Output() == RA_SOUND_I2S ? RA_SOUND_HDMI : RA_SOUND_I2S;
            Frank_Audio_Set_Output(ra_cfg.sound_out);
            ra_cfg.sound_out = Frank_Audio_Output(); /* a board with no DAC stays on HDMI */
            sound_text(sound_label, sizeof(sound_label));
            sound.Flag_To_Redraw();
            refresh = true;
            break;
        case BUTTON_INVERT:
            ra_cfg.mouse_invert = !ra_cfg.mouse_invert;
            toggle_text(invert_text, sizeof(invert_text), "Invert Mouse Y", ra_cfg.mouse_invert);
            invert.Flag_To_Redraw();
            break;
        case BUTTON_SWAP:
            ra_cfg.mouse_swap = !ra_cfg.mouse_swap;
            toggle_text(swap_text, sizeof(swap_text), "Swap Buttons", ra_cfg.mouse_swap);
            swap.Flag_To_Redraw();
            break;
        case BUTTON_SHAKE:
            ra_cfg.shake = !ra_cfg.shake;
            ra_cfg_apply();
            toggle_text(shake_text, sizeof(shake_text), "Screen Shake", ra_cfg.shake);
            shake.Flag_To_Redraw();
            break;
        case BUTTON_SMOOTH:
            ra_cfg.smooth = !ra_cfg.smooth;
            ra_cfg_apply();
            toggle_text(smooth_text, sizeof(smooth_text), "Smooth Motion", ra_cfg.smooth);
            smooth.Flag_To_Redraw();
            break;
        case BUTTON_FPS:
            ra_cfg.show_fps = !ra_cfg.show_fps;
            ra_cfg_apply();
            toggle_text(fps_text, sizeof(fps_text), "Show FPS", ra_cfg.show_fps);
            fps.Flag_To_Redraw();
            break;
        case BUTTON_SAVE:
            WWMessageBox().Process(ra_cfg_save() ? "The settings are saved to the SD card."
                                                 : "The SD card could not be written: is it in, and not locked?",
                                   TXT_OK);
            display = true;
            break;
        case BUTTON_RESTART:
            if (WWMessageBox().Process("Restart the board? Settings not saved are lost.", TXT_YES, TXT_NO) == 0)
                Frank_Restart();
            display = true;
            break;
        case BUTTON_OK:
            process = false;
            break;
        default:
            break;
        }
    }

    if (menu) return; /* it draws itself anew */
    Map.Flag_To_Redraw(true);
    Map.Render();
}
