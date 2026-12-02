// Menu keyboard object (HotRod.exe keyboard interface g_Keyboard (0x4bd0b0), vtable vt_MenuKeyboard 0x47a04c; docs/re/screens/controls.md §9a).
// Keys are DirectInput scan codes (DIK) because the original screen code, SETTINGS.CFG bindings and the
// DIK->char table are expressed in them. A press edge sets a per-DIK "pending" byte; pending() peeks it,
// consume() returns and clears it (only the first check in a frame sees a press), inject() sets it.
#pragma once

#include <array>
#include <bitset>
#include <cstdint>

namespace hr::ui {

namespace dik {
inline constexpr int Escape = 0x01, Backspace = 0x0e, Tab = 0x0f, Q = 0x10, Y = 0x15, Enter = 0x1c, LCtrl = 0x1d,
                     LShift = 0x2a, N = 0x31, RShift = 0x36, LAlt = 0x38, Space = 0x39, KpEnter = 0x9c;
}

// SDL_Scancode -> DIK (0 when the key has no DirectInput equivalent).
int dikFromScancode(int sdlScancode);
// DIK -> SDL_Scancode (0 when none); inverse of dikFromScancode.
int scancodeFromDik(int dik);
// Keyboard DIK->char table built by App_Construct (0x46ec70) (digits, upper-case letters, punctuation, keypad digits/'.').
// Returns 0 when the DIK is not in the table.
char dikChar(int dik);

class Keyboard {
public:
    void press(int dik);   // input poll: press edge
    void release(int dik); // clears pending and held
    bool pending(int dik) const { return valid(dik) && pending_[dik]; }      // vfunc +0x04
    bool consume(int dik);                                                   // vfunc +0x0c
    void inject(int dik) { if (valid(dik)) pending_[dik] = true; }           // vfunc +0x08
    bool held(int dik) const { return valid(dik) && held_[dik]; }
    void clear();

private:
    static bool valid(int dik) { return dik > 0 && dik < 256; }
    std::bitset<256> pending_, held_;
};

} // namespace hr::ui
