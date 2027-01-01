#ifndef PG_WIN_XINPUT_PADS_H
#define PG_WIN_XINPUT_PADS_H
#include <windows.h>
#include <xinput.h>
#include <cstdint>
#include <cstring>
#include "../../core/src/pg_pad_players.h"

using PFN_XInputGetState = DWORD (WINAPI *)(DWORD, XINPUT_STATE *);
static PFN_XInputGetState g_xinput = nullptr;
static HMODULE g_xinput_dll = nullptr;

static void xinput_decode(const XINPUT_STATE *state, float *sx, float *sy, unsigned *buttons, unsigned *extra) {
    const XINPUT_STATE &st = *state;
    unsigned b = 0, x = 0;
        if (sx) *sx = st.Gamepad.sThumbLX / 32767.f;
        if (sy) *sy = st.Gamepad.sThumbLY / 32767.f;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_DPAD_UP) b |= PG_PAD_UP;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_DPAD_DOWN) b |= PG_PAD_DOWN;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_DPAD_LEFT) b |= PG_PAD_LEFT;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_DPAD_RIGHT) b |= PG_PAD_RIGHT;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_A) b |= PG_PAD_A;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_B) b |= PG_PAD_B;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_START) b |= PG_PAD_MENU;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_LEFT_SHOULDER) b |= PG_PAD_LEFT;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_RIGHT_SHOULDER) b |= PG_PAD_RIGHT;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_Y) x |= 1;
        if ((st.Gamepad.wButtons & XINPUT_GAMEPAD_X) || st.Gamepad.bRightTrigger > 80) x |= 2;
    if (buttons) *buttons = b;
    if (extra) *extra = x;
}

static void xinput_load(void) {
    g_xinput_dll = LoadLibraryW(L"xinput1_4.dll");
    if (!g_xinput_dll) g_xinput_dll = LoadLibraryW(L"xinput9_1_0.dll");
    if (!g_xinput_dll) return;
    g_xinput = (PFN_XInputGetState)(void *)GetProcAddress(g_xinput_dll, "XInputGetState");
}

static int xinput_raw(float *sx, float *sy, unsigned *buttons, unsigned *extra) {
    XINPUT_STATE st;
    DWORD i;
    if (sx) *sx = 0.f;
    if (sy) *sy = 0.f;
    if (buttons) *buttons = 0;
    if (extra) *extra = 0;
    if (!g_xinput) return 0;
    for (i = 0; i < 4; i++) {
        std::memset(&st, 0, sizeof(st));
        if (g_xinput(i, &st) != ERROR_SUCCESS) continue;
        xinput_decode(&st, sx, sy, buttons, extra);
        return 1;
    }
    return 0;
}

static uint32_t xinput_mask(PgGame *g) {
    float sx, sy;
    unsigned b = 0, x = 0;
    if (!g) return 0;
    if (pg_pad_local_two(g)) {
        uint32_t m = 0;
        int slot = 0;
        if (!g_xinput) return 0;
        for (DWORD i = 0; i < 4 && slot < 2; i++) {
            XINPUT_STATE st = {};
            if (g_xinput(i, &st) != ERROR_SUCCESS) continue;
            float px = 0.f, py = 0.f;
            unsigned pb = 0, pxb = 0;
            xinput_decode(&st, &px, &py, &pb, &pxb);
            m |= pg_pad_slot_mask(g, slot, px, py, pb, (pxb & 2) != 0);
            slot++;
        }
        return m;
    }
    if (!xinput_raw(&sx, &sy, &b, &x)) return 0;
    uint32_t m = pg_pad_mask(g, sx, sy, b);
    if (x & 2) m |= PG_KEY_SMASH;
    return m;
}

#endif
