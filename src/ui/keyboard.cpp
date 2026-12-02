#include "ui/keyboard.h"

#include <utility>

#include <SDL3/SDL_scancode.h>

namespace hr::ui {

namespace {

constexpr std::pair<int, int> kMap[] = { // {SDL_Scancode, DIK}
    {SDL_SCANCODE_ESCAPE, 0x01}, {SDL_SCANCODE_1, 0x02}, {SDL_SCANCODE_2, 0x03}, {SDL_SCANCODE_3, 0x04},
    {SDL_SCANCODE_4, 0x05}, {SDL_SCANCODE_5, 0x06}, {SDL_SCANCODE_6, 0x07}, {SDL_SCANCODE_7, 0x08},
    {SDL_SCANCODE_8, 0x09}, {SDL_SCANCODE_9, 0x0a}, {SDL_SCANCODE_0, 0x0b}, {SDL_SCANCODE_MINUS, 0x0c},
    {SDL_SCANCODE_EQUALS, 0x0d}, {SDL_SCANCODE_BACKSPACE, 0x0e}, {SDL_SCANCODE_TAB, 0x0f}, {SDL_SCANCODE_Q, 0x10},
    {SDL_SCANCODE_W, 0x11}, {SDL_SCANCODE_E, 0x12}, {SDL_SCANCODE_R, 0x13}, {SDL_SCANCODE_T, 0x14},
    {SDL_SCANCODE_Y, 0x15}, {SDL_SCANCODE_U, 0x16}, {SDL_SCANCODE_I, 0x17}, {SDL_SCANCODE_O, 0x18},
    {SDL_SCANCODE_P, 0x19}, {SDL_SCANCODE_LEFTBRACKET, 0x1a}, {SDL_SCANCODE_RIGHTBRACKET, 0x1b},
    {SDL_SCANCODE_RETURN, 0x1c}, {SDL_SCANCODE_LCTRL, 0x1d}, {SDL_SCANCODE_A, 0x1e}, {SDL_SCANCODE_S, 0x1f},
    {SDL_SCANCODE_D, 0x20}, {SDL_SCANCODE_F, 0x21}, {SDL_SCANCODE_G, 0x22}, {SDL_SCANCODE_H, 0x23},
    {SDL_SCANCODE_J, 0x24}, {SDL_SCANCODE_K, 0x25}, {SDL_SCANCODE_L, 0x26}, {SDL_SCANCODE_SEMICOLON, 0x27},
    {SDL_SCANCODE_APOSTROPHE, 0x28}, {SDL_SCANCODE_GRAVE, 0x29}, {SDL_SCANCODE_LSHIFT, 0x2a},
    {SDL_SCANCODE_BACKSLASH, 0x2b}, {SDL_SCANCODE_Z, 0x2c}, {SDL_SCANCODE_X, 0x2d}, {SDL_SCANCODE_C, 0x2e},
    {SDL_SCANCODE_V, 0x2f}, {SDL_SCANCODE_B, 0x30}, {SDL_SCANCODE_N, 0x31}, {SDL_SCANCODE_M, 0x32},
    {SDL_SCANCODE_COMMA, 0x33}, {SDL_SCANCODE_PERIOD, 0x34}, {SDL_SCANCODE_SLASH, 0x35}, {SDL_SCANCODE_RSHIFT, 0x36},
    {SDL_SCANCODE_KP_MULTIPLY, 0x37}, {SDL_SCANCODE_LALT, 0x38}, {SDL_SCANCODE_SPACE, 0x39},
    {SDL_SCANCODE_CAPSLOCK, 0x3a}, {SDL_SCANCODE_F1, 0x3b}, {SDL_SCANCODE_F2, 0x3c}, {SDL_SCANCODE_F3, 0x3d},
    {SDL_SCANCODE_F4, 0x3e}, {SDL_SCANCODE_F5, 0x3f}, {SDL_SCANCODE_F6, 0x40}, {SDL_SCANCODE_F7, 0x41},
    {SDL_SCANCODE_F8, 0x42}, {SDL_SCANCODE_F9, 0x43}, {SDL_SCANCODE_F10, 0x44}, {SDL_SCANCODE_NUMLOCKCLEAR, 0x45},
    {SDL_SCANCODE_SCROLLLOCK, 0x46}, {SDL_SCANCODE_KP_7, 0x47}, {SDL_SCANCODE_KP_8, 0x48}, {SDL_SCANCODE_KP_9, 0x49},
    {SDL_SCANCODE_KP_MINUS, 0x4a}, {SDL_SCANCODE_KP_4, 0x4b}, {SDL_SCANCODE_KP_5, 0x4c}, {SDL_SCANCODE_KP_6, 0x4d},
    {SDL_SCANCODE_KP_PLUS, 0x4e}, {SDL_SCANCODE_KP_1, 0x4f}, {SDL_SCANCODE_KP_2, 0x50}, {SDL_SCANCODE_KP_3, 0x51},
    {SDL_SCANCODE_KP_0, 0x52}, {SDL_SCANCODE_KP_PERIOD, 0x53}, {SDL_SCANCODE_F11, 0x57}, {SDL_SCANCODE_F12, 0x58},
    {SDL_SCANCODE_KP_ENTER, 0x9c}, {SDL_SCANCODE_RCTRL, 0x9d}, {SDL_SCANCODE_KP_DIVIDE, 0xb5},
    {SDL_SCANCODE_PRINTSCREEN, 0xb7}, {SDL_SCANCODE_RALT, 0xb8}, {SDL_SCANCODE_PAUSE, 0xc5},
    {SDL_SCANCODE_HOME, 0xc7}, {SDL_SCANCODE_UP, 0xc8}, {SDL_SCANCODE_PAGEUP, 0xc9}, {SDL_SCANCODE_LEFT, 0xcb},
    {SDL_SCANCODE_RIGHT, 0xcd}, {SDL_SCANCODE_END, 0xcf}, {SDL_SCANCODE_DOWN, 0xd0}, {SDL_SCANCODE_PAGEDOWN, 0xd1},
    {SDL_SCANCODE_INSERT, 0xd2}, {SDL_SCANCODE_DELETE, 0xd3},
};

constexpr std::pair<int, char> kChars[] = { // App_Construct (0x46ec70)
    {0x02, '1'}, {0x03, '2'}, {0x04, '3'}, {0x05, '4'}, {0x06, '5'}, {0x07, '6'}, {0x08, '7'}, {0x09, '8'},
    {0x0a, '9'}, {0x0b, '0'}, {0x1e, 'A'}, {0x30, 'B'}, {0x2e, 'C'}, {0x20, 'D'}, {0x12, 'E'}, {0x21, 'F'},
    {0x22, 'G'}, {0x23, 'H'}, {0x17, 'I'}, {0x24, 'J'}, {0x25, 'K'}, {0x26, 'L'}, {0x32, 'M'}, {0x31, 'N'},
    {0x18, 'O'}, {0x19, 'P'}, {0x10, 'Q'}, {0x13, 'R'}, {0x1f, 'S'}, {0x14, 'T'}, {0x16, 'U'}, {0x2f, 'V'},
    {0x11, 'W'}, {0x2d, 'X'}, {0x15, 'Y'}, {0x2c, 'Z'}, {0x27, ';'}, {0x28, '\''}, {0x33, ','}, {0x34, '.'},
    {0x0c, '-'}, {0x0d, '='}, {0x1a, '['}, {0x1b, ']'}, {0x2b, '\\'}, {0x35, '/'}, {0x53, '.'}, {0x52, '0'},
    {0x4f, '1'}, {0x50, '2'}, {0x51, '3'}, {0x4b, '4'}, {0x4c, '5'}, {0x4d, '6'}, {0x47, '7'}, {0x48, '8'},
    {0x49, '9'},
};

} // namespace

int dikFromScancode(int sc)
{
    for (auto [s, d] : kMap)
        if (s == sc) return d;
    return 0;
}

int scancodeFromDik(int dk)
{
    for (auto [s, d] : kMap)
        if (d == dk) return s;
    return 0;
}

char dikChar(int dk)
{
    for (auto [d, c] : kChars)
        if (d == dk) return c;
    return 0;
}

void Keyboard::press(int d)
{
    if (!valid(d)) return;
    if (!held_[d]) pending_[d] = true; // edge only: OS auto-repeat does not re-arm the key
    held_[d] = true;
}

void Keyboard::release(int d)
{
    if (!valid(d)) return;
    held_[d] = false;
    pending_[d] = false;
}

bool Keyboard::consume(int d)
{
    if (!pending(d)) return false;
    pending_[d] = false;
    return true;
}

void Keyboard::clear()
{
    pending_.reset();
    held_.reset();
}

} // namespace hr::ui
