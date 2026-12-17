#include "keybind/KeyCode.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <sstream>

namespace keybind {
namespace {

constexpr std::array kKeyDescriptors{
    // Keyboard: Function & System row
    KeyDescriptor{0x01, 0x1B, InputDevice::Keyboard, "ESCAPE", "Esc", false, true},
    KeyDescriptor{0x3B, 0x70, InputDevice::Keyboard, "F1", "F1", false, false},
    KeyDescriptor{0x3C, 0x71, InputDevice::Keyboard, "F2", "F2", false, false},
    KeyDescriptor{0x3D, 0x72, InputDevice::Keyboard, "F3", "F3", false, false},
    KeyDescriptor{0x3E, 0x73, InputDevice::Keyboard, "F4", "F4", false, false},
    KeyDescriptor{0x3F, 0x74, InputDevice::Keyboard, "F5", "F5", false, false},
    KeyDescriptor{0x40, 0x75, InputDevice::Keyboard, "F6", "F6", false, false},
    KeyDescriptor{0x41, 0x76, InputDevice::Keyboard, "F7", "F7", false, false},
    KeyDescriptor{0x42, 0x77, InputDevice::Keyboard, "F8", "F8", false, false},
    KeyDescriptor{0x43, 0x78, InputDevice::Keyboard, "F9", "F9", false, false},
    KeyDescriptor{0x44, 0x79, InputDevice::Keyboard, "F10", "F10", false, false},
    KeyDescriptor{0x57, 0x7A, InputDevice::Keyboard, "F11", "F11", false, false},
    KeyDescriptor{0x58, 0x7B, InputDevice::Keyboard, "F12", "F12", false, false},
    KeyDescriptor{0xB7, 0x2C, InputDevice::Keyboard, "PRINTSCREEN", "PrtSc", false, true},
    KeyDescriptor{0x46, 0x91, InputDevice::Keyboard, "SCROLLLOCK", "ScrLk", false, true},
    KeyDescriptor{0xC5, 0x13, InputDevice::Keyboard, "PAUSE", "Pause", false, true},

    // Keyboard: Number row
    KeyDescriptor{0x29, 0xC0, InputDevice::Keyboard, "TILDE", "~", false, true},
    KeyDescriptor{0x02, 0x31, InputDevice::Keyboard, "1", "1", false, false},
    KeyDescriptor{0x03, 0x32, InputDevice::Keyboard, "2", "2", false, false},
    KeyDescriptor{0x04, 0x33, InputDevice::Keyboard, "3", "3", false, false},
    KeyDescriptor{0x05, 0x34, InputDevice::Keyboard, "4", "4", false, false},
    KeyDescriptor{0x06, 0x35, InputDevice::Keyboard, "5", "5", false, false},
    KeyDescriptor{0x07, 0x36, InputDevice::Keyboard, "6", "6", false, false},
    KeyDescriptor{0x08, 0x37, InputDevice::Keyboard, "7", "7", false, false},
    KeyDescriptor{0x09, 0x38, InputDevice::Keyboard, "8", "8", false, false},
    KeyDescriptor{0x0A, 0x39, InputDevice::Keyboard, "9", "9", false, false},
    KeyDescriptor{0x0B, 0x30, InputDevice::Keyboard, "0", "0", false, false},
    KeyDescriptor{0x0C, 0xBD, InputDevice::Keyboard, "-", "-", false, false},
    KeyDescriptor{0x0D, 0xBB, InputDevice::Keyboard, "=", "=", false, false},
    KeyDescriptor{0x0E, 0x08, InputDevice::Keyboard, "BACKSPACE", "Bksp", false, false},

    // Keyboard: QWERTY row
    KeyDescriptor{0x0F, 0x09, InputDevice::Keyboard, "TAB", "Tab", false, false},
    KeyDescriptor{0x10, 0x51, InputDevice::Keyboard, "Q", "Q", false, false},
    KeyDescriptor{0x11, 0x57, InputDevice::Keyboard, "W", "W", false, false},
    KeyDescriptor{0x12, 0x45, InputDevice::Keyboard, "E", "E", false, false},
    KeyDescriptor{0x13, 0x52, InputDevice::Keyboard, "R", "R", false, false},
    KeyDescriptor{0x14, 0x54, InputDevice::Keyboard, "T", "T", false, false},
    KeyDescriptor{0x15, 0x59, InputDevice::Keyboard, "Y", "Y", false, false},
    KeyDescriptor{0x16, 0x55, InputDevice::Keyboard, "U", "U", false, false},
    KeyDescriptor{0x17, 0x49, InputDevice::Keyboard, "I", "I", false, false},
    KeyDescriptor{0x18, 0x4F, InputDevice::Keyboard, "O", "O", false, false},
    KeyDescriptor{0x19, 0x50, InputDevice::Keyboard, "P", "P", false, false},
    KeyDescriptor{0x1A, 0xDB, InputDevice::Keyboard, "[", "[", false, false},
    KeyDescriptor{0x1B, 0xDD, InputDevice::Keyboard, "]", "]", false, false},
    KeyDescriptor{0x2B, 0xDC, InputDevice::Keyboard, "BACKSLASH", "\\", false, false},

    // Keyboard: ASDF row
    KeyDescriptor{0x3A, 0x14, InputDevice::Keyboard, "CAPSLOCK", "Caps", false, true},
    KeyDescriptor{0x1E, 0x41, InputDevice::Keyboard, "A", "A", false, false},
    KeyDescriptor{0x1F, 0x53, InputDevice::Keyboard, "S", "S", false, false},
    KeyDescriptor{0x20, 0x44, InputDevice::Keyboard, "D", "D", false, false},
    KeyDescriptor{0x21, 0x46, InputDevice::Keyboard, "F", "F", false, false},
    KeyDescriptor{0x22, 0x47, InputDevice::Keyboard, "G", "G", false, false},
    KeyDescriptor{0x23, 0x48, InputDevice::Keyboard, "H", "H", false, false},
    KeyDescriptor{0x24, 0x4A, InputDevice::Keyboard, "J", "J", false, false},
    KeyDescriptor{0x25, 0x4B, InputDevice::Keyboard, "K", "K", false, false},
    KeyDescriptor{0x26, 0x4C, InputDevice::Keyboard, "L", "L", false, false},
    KeyDescriptor{0x27, 0xBA, InputDevice::Keyboard, ";", ";", false, false},
    KeyDescriptor{0x28, 0xDE, InputDevice::Keyboard, "'", "'", false, false},
    KeyDescriptor{0x1C, 0x0D, InputDevice::Keyboard, "ENTER", "Enter", false, false},

    // Keyboard: ZXCV row
    KeyDescriptor{0x2A, 0xA0, InputDevice::Keyboard, "LSHIFT", "LShift", true, true},
    KeyDescriptor{0x2C, 0x5A, InputDevice::Keyboard, "Z", "Z", false, false},
    KeyDescriptor{0x2D, 0x58, InputDevice::Keyboard, "X", "X", false, false},
    KeyDescriptor{0x2E, 0x43, InputDevice::Keyboard, "C", "C", false, false},
    KeyDescriptor{0x2F, 0x56, InputDevice::Keyboard, "V", "V", false, false},
    KeyDescriptor{0x30, 0x42, InputDevice::Keyboard, "B", "B", false, false},
    KeyDescriptor{0x31, 0x4E, InputDevice::Keyboard, "N", "N", false, false},
    KeyDescriptor{0x32, 0x4D, InputDevice::Keyboard, "M", "M", false, false},
    KeyDescriptor{0x33, 0xBC, InputDevice::Keyboard, ",", ",", false, false},
    KeyDescriptor{0x34, 0xBE, InputDevice::Keyboard, ".", ".", false, false},
    KeyDescriptor{0x35, 0xBF, InputDevice::Keyboard, "/", "/", false, false},
    KeyDescriptor{0x36, 0xA1, InputDevice::Keyboard, "RSHIFT", "RShift", true, true},

    // Keyboard: Bottom row
    KeyDescriptor{0x1D, 0xA2, InputDevice::Keyboard, "LCTRL", "LCtrl", true, true},
    KeyDescriptor{0xDB, 0x5B, InputDevice::Keyboard, "LWIN", "LWin", false, true},
    KeyDescriptor{0x38, 0xA4, InputDevice::Keyboard, "LALT", "LAlt", true, true},
    KeyDescriptor{0x39, 0x20, InputDevice::Keyboard, "SPACE", "Space", false, false},
    KeyDescriptor{0xB8, 0xA5, InputDevice::Keyboard, "RALT", "RAlt", true, true},
    KeyDescriptor{0xDC, 0x5C, InputDevice::Keyboard, "RWIN", "RWin", false, true},
    KeyDescriptor{0xDD, 0x5D, InputDevice::Keyboard, "APPS", "Menu", false, true},
    KeyDescriptor{0x9D, 0xA3, InputDevice::Keyboard, "RCTRL", "RCtrl", true, true},

    // Keyboard: Navigation & Arrows
    KeyDescriptor{0xD2, 0x2D, InputDevice::Keyboard, "INSERT", "Ins", false, false},
    KeyDescriptor{0xC7, 0x24, InputDevice::Keyboard, "HOME", "Home", false, false},
    KeyDescriptor{0xC9, 0x21, InputDevice::Keyboard, "PAGEUP", "PgUp", false, false},
    KeyDescriptor{0xD3, 0x2E, InputDevice::Keyboard, "DELETE", "Del", false, false},
    KeyDescriptor{0xCF, 0x23, InputDevice::Keyboard, "END", "End", false, false},
    KeyDescriptor{0xD1, 0x22, InputDevice::Keyboard, "PAGEDOWN", "PgDn", false, false},
    KeyDescriptor{0xC8, 0x26, InputDevice::Keyboard, "UP", "Up", false, false},
    KeyDescriptor{0xCB, 0x25, InputDevice::Keyboard, "LEFT", "Left", false, false},
    KeyDescriptor{0xD0, 0x28, InputDevice::Keyboard, "DOWN", "Down", false, false},
    KeyDescriptor{0xCD, 0x27, InputDevice::Keyboard, "RIGHT", "Right", false, false},

    // Keyboard: Numpad
    KeyDescriptor{0x45, 0x90, InputDevice::Keyboard, "NUMLOCK", "NumLk", false, true},
    KeyDescriptor{0xB5, 0x6F, InputDevice::Keyboard, "NUMPAD/", "KP/", false, false},
    KeyDescriptor{0x37, 0x6A, InputDevice::Keyboard, "NUMPAD*", "KP*", false, false},
    KeyDescriptor{0x4A, 0x6D, InputDevice::Keyboard, "NUMPAD-", "KP-", false, false},
    KeyDescriptor{0x47, 0x67, InputDevice::Keyboard, "NUMPAD7", "KP7", false, false},
    KeyDescriptor{0x48, 0x68, InputDevice::Keyboard, "NUMPAD8", "KP8", false, false},
    KeyDescriptor{0x49, 0x69, InputDevice::Keyboard, "NUMPAD9", "KP9", false, false},
    KeyDescriptor{0x4E, 0x6B, InputDevice::Keyboard, "NUMPAD+", "KP+", false, false},
    KeyDescriptor{0x4B, 0x64, InputDevice::Keyboard, "NUMPAD4", "KP4", false, false},
    KeyDescriptor{0x4C, 0x65, InputDevice::Keyboard, "NUMPAD5", "KP5", false, false},
    KeyDescriptor{0x4D, 0x66, InputDevice::Keyboard, "NUMPAD6", "KP6", false, false},
    KeyDescriptor{0x4F, 0x61, InputDevice::Keyboard, "NUMPAD1", "KP1", false, false},
    KeyDescriptor{0x50, 0x62, InputDevice::Keyboard, "NUMPAD2", "KP2", false, false},
    KeyDescriptor{0x51, 0x63, InputDevice::Keyboard, "NUMPAD3", "KP3", false, false},
    KeyDescriptor{0x9C, 0x0D, InputDevice::Keyboard, "NUMPADENTER", "KPEnt", false, false},
    KeyDescriptor{0x52, 0x60, InputDevice::Keyboard, "NUMPAD0", "KP0", false, false},
    KeyDescriptor{0x53, 0x6E, InputDevice::Keyboard, "NUMPAD.", "KP.", false, false},

    // Mouse (SKSE scan codes 256-265)
    KeyDescriptor{256, 0x01, InputDevice::Mouse, "MOUSE1", "LMB", false, false},
    KeyDescriptor{257, 0x02, InputDevice::Mouse, "MOUSE2", "RMB", false, false},
    KeyDescriptor{258, 0x04, InputDevice::Mouse, "MOUSE3", "MMB", false, false},
    KeyDescriptor{259, 0x05, InputDevice::Mouse, "MOUSE4", "M4", false, false},
    KeyDescriptor{260, 0x06, InputDevice::Mouse, "MOUSE5", "M5", false, false},
    KeyDescriptor{261, 0, InputDevice::Mouse, "MOUSE6", "M6", false, false},
    KeyDescriptor{262, 0, InputDevice::Mouse, "MOUSE7", "M7", false, false},
    KeyDescriptor{263, 0, InputDevice::Mouse, "MOUSE8", "M8", false, false},
    KeyDescriptor{264, 0, InputDevice::Mouse, "MWHEELUP", "WhlUp", false, false},
    KeyDescriptor{265, 0, InputDevice::Mouse, "MWHEELDOWN", "WhlDn", false, false},

    // Gamepad (SKSE scan codes 266-281)
    KeyDescriptor{266, 0, InputDevice::Gamepad, "GP_DPAD_UP", "DUp", false, false},
    KeyDescriptor{267, 0, InputDevice::Gamepad, "GP_DPAD_DOWN", "DDown", false, false},
    KeyDescriptor{268, 0, InputDevice::Gamepad, "GP_DPAD_LEFT", "DLeft", false, false},
    KeyDescriptor{269, 0, InputDevice::Gamepad, "GP_DPAD_RIGHT", "DRight", false, false},
    KeyDescriptor{270, 0, InputDevice::Gamepad, "GP_START", "Start", false, false},
    KeyDescriptor{271, 0, InputDevice::Gamepad, "GP_BACK", "Back", false, false},
    KeyDescriptor{272, 0, InputDevice::Gamepad, "GP_LTHUMB", "L3", false, false},
    KeyDescriptor{273, 0, InputDevice::Gamepad, "GP_RTHUMB", "R3", false, false},
    KeyDescriptor{274, 0, InputDevice::Gamepad, "GP_LB", "LB", false, false},
    KeyDescriptor{275, 0, InputDevice::Gamepad, "GP_RB", "RB", false, false},
    KeyDescriptor{276, 0, InputDevice::Gamepad, "GP_A", "A", false, false},
    KeyDescriptor{277, 0, InputDevice::Gamepad, "GP_B", "B", false, false},
    KeyDescriptor{278, 0, InputDevice::Gamepad, "GP_X", "X", false, false},
    KeyDescriptor{279, 0, InputDevice::Gamepad, "GP_Y", "Y", false, false},
    KeyDescriptor{280, 0, InputDevice::Gamepad, "GP_LT", "LT", false, false},
    KeyDescriptor{281, 0, InputDevice::Gamepad, "GP_RT", "RT", false, false},
};

constexpr std::array kKeyboardLayout{
    // Row 0: Function row + System keys
    KeyboardKeyLayout{0, 0.0F, 1.0F, 0x01, "Esc"},
    KeyboardKeyLayout{0, 2.0F, 1.0F, 0x3B, "F1"},
    KeyboardKeyLayout{0, 3.0F, 1.0F, 0x3C, "F2"},
    KeyboardKeyLayout{0, 4.0F, 1.0F, 0x3D, "F3"},
    KeyboardKeyLayout{0, 5.0F, 1.0F, 0x3E, "F4"},
    KeyboardKeyLayout{0, 6.5F, 1.0F, 0x3F, "F5"},
    KeyboardKeyLayout{0, 7.5F, 1.0F, 0x40, "F6"},
    KeyboardKeyLayout{0, 8.5F, 1.0F, 0x41, "F7"},
    KeyboardKeyLayout{0, 9.5F, 1.0F, 0x42, "F8"},
    KeyboardKeyLayout{0, 11.0F, 1.0F, 0x43, "F9"},
    KeyboardKeyLayout{0, 12.0F, 1.0F, 0x44, "F10"},
    KeyboardKeyLayout{0, 13.0F, 1.0F, 0x57, "F11"},
    KeyboardKeyLayout{0, 14.0F, 1.0F, 0x58, "F12"},
    KeyboardKeyLayout{0, 15.4F, 1.0F, 0xB7, "PrtSc"},
    KeyboardKeyLayout{0, 16.4F, 1.0F, 0x46, "ScrLk"},
    KeyboardKeyLayout{0, 17.4F, 1.0F, 0xC5, "Pause"},

    // Row 1: Number row + Nav top + Numpad top
    KeyboardKeyLayout{1, 0.0F, 1.0F, 0x29, "~"},
    KeyboardKeyLayout{1, 1.0F, 1.0F, 0x02, "1"},
    KeyboardKeyLayout{1, 2.0F, 1.0F, 0x03, "2"},
    KeyboardKeyLayout{1, 3.0F, 1.0F, 0x04, "3"},
    KeyboardKeyLayout{1, 4.0F, 1.0F, 0x05, "4"},
    KeyboardKeyLayout{1, 5.0F, 1.0F, 0x06, "5"},
    KeyboardKeyLayout{1, 6.0F, 1.0F, 0x07, "6"},
    KeyboardKeyLayout{1, 7.0F, 1.0F, 0x08, "7"},
    KeyboardKeyLayout{1, 8.0F, 1.0F, 0x09, "8"},
    KeyboardKeyLayout{1, 9.0F, 1.0F, 0x0A, "9"},
    KeyboardKeyLayout{1, 10.0F, 1.0F, 0x0B, "0"},
    KeyboardKeyLayout{1, 11.0F, 1.0F, 0x0C, "-"},
    KeyboardKeyLayout{1, 12.0F, 1.0F, 0x0D, "="},
    KeyboardKeyLayout{1, 13.0F, 2.0F, 0x0E, "Bksp"},
    KeyboardKeyLayout{1, 15.4F, 1.0F, 0xD2, "Ins"},
    KeyboardKeyLayout{1, 16.4F, 1.0F, 0xC7, "Home"},
    KeyboardKeyLayout{1, 17.4F, 1.0F, 0xC9, "PgUp"},
    KeyboardKeyLayout{1, 18.8F, 1.0F, 0x45, "NumLk"},
    KeyboardKeyLayout{1, 19.8F, 1.0F, 0xB5, "KP/"},
    KeyboardKeyLayout{1, 20.8F, 1.0F, 0x37, "KP*"},
    KeyboardKeyLayout{1, 21.8F, 1.0F, 0x4A, "KP-"},

    // Row 2: QWERTY row + Nav bottom + Numpad 7-9
    KeyboardKeyLayout{2, 0.0F, 1.5F, 0x0F, "Tab"},
    KeyboardKeyLayout{2, 1.5F, 1.0F, 0x10, "Q"},
    KeyboardKeyLayout{2, 2.5F, 1.0F, 0x11, "W"},
    KeyboardKeyLayout{2, 3.5F, 1.0F, 0x12, "E"},
    KeyboardKeyLayout{2, 4.5F, 1.0F, 0x13, "R"},
    KeyboardKeyLayout{2, 5.5F, 1.0F, 0x14, "T"},
    KeyboardKeyLayout{2, 6.5F, 1.0F, 0x15, "Y"},
    KeyboardKeyLayout{2, 7.5F, 1.0F, 0x16, "U"},
    KeyboardKeyLayout{2, 8.5F, 1.0F, 0x17, "I"},
    KeyboardKeyLayout{2, 9.5F, 1.0F, 0x18, "O"},
    KeyboardKeyLayout{2, 10.5F, 1.0F, 0x19, "P"},
    KeyboardKeyLayout{2, 11.5F, 1.0F, 0x1A, "["},
    KeyboardKeyLayout{2, 12.5F, 1.0F, 0x1B, "]"},
    KeyboardKeyLayout{2, 13.5F, 1.5F, 0x2B, "\\"},
    KeyboardKeyLayout{2, 15.4F, 1.0F, 0xD3, "Del"},
    KeyboardKeyLayout{2, 16.4F, 1.0F, 0xCF, "End"},
    KeyboardKeyLayout{2, 17.4F, 1.0F, 0xD1, "PgDn"},
    KeyboardKeyLayout{2, 18.8F, 1.0F, 0x47, "KP7"},
    KeyboardKeyLayout{2, 19.8F, 1.0F, 0x48, "KP8"},
    KeyboardKeyLayout{2, 20.8F, 1.0F, 0x49, "KP9"},
    KeyboardKeyLayout{2, 21.8F, 1.0F, 0x4E, "KP+"},

    // Row 3: ASDF row + Numpad 4-6
    KeyboardKeyLayout{3, 0.0F, 1.75F, 0x3A, "Caps"},
    KeyboardKeyLayout{3, 1.75F, 1.0F, 0x1E, "A"},
    KeyboardKeyLayout{3, 2.75F, 1.0F, 0x1F, "S"},
    KeyboardKeyLayout{3, 3.75F, 1.0F, 0x20, "D"},
    KeyboardKeyLayout{3, 4.75F, 1.0F, 0x21, "F"},
    KeyboardKeyLayout{3, 5.75F, 1.0F, 0x22, "G"},
    KeyboardKeyLayout{3, 6.75F, 1.0F, 0x23, "H"},
    KeyboardKeyLayout{3, 7.75F, 1.0F, 0x24, "J"},
    KeyboardKeyLayout{3, 8.75F, 1.0F, 0x25, "K"},
    KeyboardKeyLayout{3, 9.75F, 1.0F, 0x26, "L"},
    KeyboardKeyLayout{3, 10.75F, 1.0F, 0x27, ";"},
    KeyboardKeyLayout{3, 11.75F, 1.0F, 0x28, "'"},
    KeyboardKeyLayout{3, 12.75F, 2.25F, 0x1C, "Enter"},
    KeyboardKeyLayout{3, 18.8F, 1.0F, 0x4B, "KP4"},
    KeyboardKeyLayout{3, 19.8F, 1.0F, 0x4C, "KP5"},
    KeyboardKeyLayout{3, 20.8F, 1.0F, 0x4D, "KP6"},

    // Row 4: ZXCV row + Up arrow + Numpad 1-3 + KPEnter
    KeyboardKeyLayout{4, 0.0F, 2.25F, 0x2A, "LShift"},
    KeyboardKeyLayout{4, 2.25F, 1.0F, 0x2C, "Z"},
    KeyboardKeyLayout{4, 3.25F, 1.0F, 0x2D, "X"},
    KeyboardKeyLayout{4, 4.25F, 1.0F, 0x2E, "C"},
    KeyboardKeyLayout{4, 5.25F, 1.0F, 0x2F, "V"},
    KeyboardKeyLayout{4, 6.25F, 1.0F, 0x30, "B"},
    KeyboardKeyLayout{4, 7.25F, 1.0F, 0x31, "N"},
    KeyboardKeyLayout{4, 8.25F, 1.0F, 0x32, "M"},
    KeyboardKeyLayout{4, 9.25F, 1.0F, 0x33, ","},
    KeyboardKeyLayout{4, 10.25F, 1.0F, 0x34, "."},
    KeyboardKeyLayout{4, 11.25F, 1.0F, 0x35, "/"},
    KeyboardKeyLayout{4, 12.25F, 2.75F, 0x36, "RShift"},
    KeyboardKeyLayout{4, 16.4F, 1.0F, 0xC8, "Up"},
    KeyboardKeyLayout{4, 18.8F, 1.0F, 0x4F, "KP1"},
    KeyboardKeyLayout{4, 19.8F, 1.0F, 0x50, "KP2"},
    KeyboardKeyLayout{4, 20.8F, 1.0F, 0x51, "KP3"},
    KeyboardKeyLayout{4, 21.8F, 1.0F, 0x9C, "KPEnt"},

    // Row 5: Bottom row + Arrows + Numpad 0 / .
    KeyboardKeyLayout{5, 0.0F, 1.25F, 0x1D, "LCtrl"},
    KeyboardKeyLayout{5, 1.25F, 1.25F, 0xDB, "LWin"},
    KeyboardKeyLayout{5, 2.5F, 1.25F, 0x38, "LAlt"},
    KeyboardKeyLayout{5, 3.75F, 6.25F, 0x39, "Space"},
    KeyboardKeyLayout{5, 10.0F, 1.25F, 0xB8, "RAlt"},
    KeyboardKeyLayout{5, 11.25F, 1.25F, 0xDC, "RWin"},
    KeyboardKeyLayout{5, 12.5F, 1.25F, 0xDD, "Menu"},
    KeyboardKeyLayout{5, 13.75F, 1.25F, 0x9D, "RCtrl"},
    KeyboardKeyLayout{5, 15.4F, 1.0F, 0xCB, "Left"},
    KeyboardKeyLayout{5, 16.4F, 1.0F, 0xD0, "Down"},
    KeyboardKeyLayout{5, 17.4F, 1.0F, 0xCD, "Right"},
    KeyboardKeyLayout{5, 18.8F, 2.0F, 0x52, "KP0"},
    KeyboardKeyLayout{5, 20.8F, 1.0F, 0x53, "KP."},
};

struct KeyAlias {
    std::string_view alias;
    std::uint32_t dxScanCode;
};

constexpr std::array kKeyAliases{
    KeyAlias{"ESC", 0x01},
    KeyAlias{"DEL", 0xD3},
    KeyAlias{"INS", 0xD2},
    KeyAlias{"PGUP", 0xC9},
    KeyAlias{"PG_UP", 0xC9},
    KeyAlias{"PRIOR", 0xC9},
    KeyAlias{"PGDN", 0xD1},
    KeyAlias{"PG_DN", 0xD1},
    KeyAlias{"PG_DOWN", 0xD1},
    KeyAlias{"NEXT", 0xD1},
    KeyAlias{"GRAVE", 0x29},
    KeyAlias{"BACKQUOTE", 0x29},
    KeyAlias{"CONSOLE", 0x29},
    KeyAlias{"~", 0x29},
    KeyAlias{"`", 0x29},
    KeyAlias{"MINUS", 0x0C},
    KeyAlias{"EQUALS", 0x0D},
    KeyAlias{"EQUAL", 0x0D},
    KeyAlias{"LBRACKET", 0x1A},
    KeyAlias{"RBRACKET", 0x1B},
    KeyAlias{"SEMICOLON", 0x27},
    KeyAlias{"APOSTROPHE", 0x28},
    KeyAlias{"QUOTE", 0x28},
    KeyAlias{"COMMA", 0x33},
    KeyAlias{"PERIOD", 0x34},
    KeyAlias{"SLASH", 0x35},
    KeyAlias{"\\", 0x2B},
    KeyAlias{"RETURN", 0x1C},
    KeyAlias{"BKSP", 0x0E},
    KeyAlias{"BACK", 0x0E},
    KeyAlias{"SPACEBAR", 0x39},
    KeyAlias{"CAPS", 0x3A},
    KeyAlias{"PRTSC", 0xB7},
    KeyAlias{"PRINTSCR", 0xB7},
    KeyAlias{"SNAPSHOT", 0xB7},
    KeyAlias{"SCRLK", 0x46},
    KeyAlias{"NUMLK", 0x45},
    KeyAlias{"LCONTROL", 0x1D},
    KeyAlias{"RCONTROL", 0x9D},
    KeyAlias{"LMENU", 0x38},
    KeyAlias{"RMENU", 0xB8},
    KeyAlias{"WIN", 0xDB},
    KeyAlias{"APPS", 0xDD},
    KeyAlias{"MENU", 0xDD},
    KeyAlias{"NUM0", 0x52},
    KeyAlias{"NUM1", 0x4F},
    KeyAlias{"NUM2", 0x50},
    KeyAlias{"NUM3", 0x51},
    KeyAlias{"NUM4", 0x4B},
    KeyAlias{"NUM5", 0x4C},
    KeyAlias{"NUM6", 0x4D},
    KeyAlias{"NUM7", 0x47},
    KeyAlias{"NUM8", 0x48},
    KeyAlias{"NUM9", 0x49},
    KeyAlias{"KP0", 0x52},
    KeyAlias{"KP1", 0x4F},
    KeyAlias{"KP2", 0x50},
    KeyAlias{"KP3", 0x51},
    KeyAlias{"KP4", 0x4B},
    KeyAlias{"KP5", 0x4C},
    KeyAlias{"KP6", 0x4D},
    KeyAlias{"KP7", 0x47},
    KeyAlias{"KP8", 0x48},
    KeyAlias{"KP9", 0x49},
    KeyAlias{"KP_0", 0x52},
    KeyAlias{"KP_1", 0x4F},
    KeyAlias{"KP_2", 0x50},
    KeyAlias{"KP_3", 0x51},
    KeyAlias{"KP_4", 0x4B},
    KeyAlias{"KP_5", 0x4C},
    KeyAlias{"KP_6", 0x4D},
    KeyAlias{"KP_7", 0x47},
    KeyAlias{"KP_8", 0x48},
    KeyAlias{"KP_9", 0x49},
    KeyAlias{"NUMPADADD", 0x4E},
    KeyAlias{"NUMPAD_ADD", 0x4E},
    KeyAlias{"NUMPADPLUS", 0x4E},
    KeyAlias{"KP+", 0x4E},
    KeyAlias{"KP_PLUS", 0x4E},
    KeyAlias{"NUMPADSUBTRACT", 0x4A},
    KeyAlias{"NUMPAD_SUBTRACT", 0x4A},
    KeyAlias{"NUMPADMINUS", 0x4A},
    KeyAlias{"KP-", 0x4A},
    KeyAlias{"KP_MINUS", 0x4A},
    KeyAlias{"NUMPADMULTIPLY", 0x37},
    KeyAlias{"NUMPAD_MULTIPLY", 0x37},
    KeyAlias{"KP*", 0x37},
    KeyAlias{"KP_MULTIPLY", 0x37},
    KeyAlias{"NUMPADDIVIDE", 0xB5},
    KeyAlias{"NUMPAD_DIVIDE", 0xB5},
    KeyAlias{"KP/", 0xB5},
    KeyAlias{"KP_DIVIDE", 0xB5},
    KeyAlias{"NUMPADDECIMAL", 0x53},
    KeyAlias{"NUMPAD_DECIMAL", 0x53},
    KeyAlias{"KP.", 0x53},
    KeyAlias{"KP_DECIMAL", 0x53},
    KeyAlias{"NUMPAD_ENTER", 0x9C},
    KeyAlias{"KPENT", 0x9C},
    KeyAlias{"KP_ENTER", 0x9C},
    KeyAlias{"LMB", 256},
    KeyAlias{"MOUSE_LEFT", 256},
    KeyAlias{"MOUSELEFT", 256},
    KeyAlias{"RMB", 257},
    KeyAlias{"MOUSE_RIGHT", 257},
    KeyAlias{"MOUSERIGHT", 257},
    KeyAlias{"MMB", 258},
    KeyAlias{"MOUSE_MIDDLE", 258},
    KeyAlias{"MOUSEMIDDLE", 258},
    KeyAlias{"XBUTTON1", 259},
    KeyAlias{"XBUTTON2", 260},
    KeyAlias{"WHEELUP", 264},
    KeyAlias{"MOUSEWHEELUP", 264},
    KeyAlias{"WHEELDOWN", 265},
    KeyAlias{"MOUSEWHEELDOWN", 265},
};

[[nodiscard]] std::string_view trimAscii(std::string_view view) noexcept {
    while (!view.empty() && std::isspace(static_cast<unsigned char>(view.front()))) {
        view.remove_prefix(1);
    }
    while (!view.empty() && std::isspace(static_cast<unsigned char>(view.back()))) {
        view.remove_suffix(1);
    }
    return view;
}

[[nodiscard]] bool ciEquals(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        const auto ca = static_cast<unsigned char>(a[i]);
        const auto cb = static_cast<unsigned char>(b[i]);
        if (std::toupper(ca) != std::toupper(cb)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::optional<std::uint8_t> parseModifierToken(std::string_view token) noexcept {
    if (ciEquals(token, "SHIFT") || ciEquals(token, "LSHIFT") || ciEquals(token, "RSHIFT")) {
        return ModifierFlags::Shift;
    }
    if (ciEquals(token, "CTRL") || ciEquals(token, "CONTROL") ||
        ciEquals(token, "LCTRL") || ciEquals(token, "RCTRL")) {
        return ModifierFlags::Ctrl;
    }
    if (ciEquals(token, "ALT") || ciEquals(token, "LALT") || ciEquals(token, "RALT") ||
        ciEquals(token, "MENU")) {
        return ModifierFlags::Alt;
    }
    return std::nullopt;
}

}  // namespace

std::span<const KeyDescriptor> allKeyDescriptors() noexcept {
    return kKeyDescriptors;
}

std::span<const KeyboardKeyLayout> keyboardLayoutRows() noexcept {
    return kKeyboardLayout;
}

std::optional<KeyDescriptor> findByDxScanCode(std::uint32_t dxScanCode) noexcept {
    for (const auto& desc : kKeyDescriptors) {
        if (desc.dxScanCode == dxScanCode) {
            return desc;
        }
    }
    return std::nullopt;
}

std::optional<std::uint32_t> dxScanCodeFromWin32Vk(std::uint32_t win32Vk) noexcept {
    if (win32Vk == 0) {
        return std::nullopt;
    }
    for (const auto& desc : kKeyDescriptors) {
        if (desc.win32Vk == win32Vk) {
            return desc.dxScanCode;
        }
    }
    switch (win32Vk) {
    case 0x10:  // VK_SHIFT
        return 0x2A;
    case 0x11:  // VK_CONTROL
        return 0x1D;
    case 0x12:  // VK_MENU
        return 0x38;
    default:
        return std::nullopt;
    }
}

std::optional<std::uint32_t> win32VkFromDxScanCode(std::uint32_t dxScanCode) noexcept {
    const auto desc = findByDxScanCode(dxScanCode);
    if (!desc || desc->win32Vk == 0) {
        return std::nullopt;
    }
    return desc->win32Vk;
}

InputDevice deviceFromDxScanCode(std::uint32_t dxScanCode) noexcept {
    if (dxScanCode >= 256u && dxScanCode <= 265u) {
        return InputDevice::Mouse;
    }
    if (dxScanCode >= 266u && dxScanCode <= 281u) {
        return InputDevice::Gamepad;
    }
    return InputDevice::Keyboard;
}

bool isModifierScanCode(std::uint32_t dxScanCode) noexcept {
    const auto desc = findByDxScanCode(dxScanCode);
    return desc && desc->isModifier;
}

bool isReservedSystemKey(std::uint32_t dxScanCode) noexcept {
    const auto desc = findByDxScanCode(dxScanCode);
    return desc && desc->isReservedSystem;
}

std::optional<std::uint32_t> parseKeyName(std::string_view text) noexcept {
    const auto trimmed = trimAscii(text);
    if (trimmed.empty()) {
        return std::nullopt;
    }

    for (const auto& desc : kKeyDescriptors) {
        if (ciEquals(trimmed, desc.canonicalName) || ciEquals(trimmed, desc.shortLabel)) {
            return desc.dxScanCode;
        }
    }
    for (const auto& entry : kKeyAliases) {
        if (ciEquals(trimmed, entry.alias)) {
            return entry.dxScanCode;
        }
    }

    std::uint32_t parsed = 0;
    const char* begin = trimmed.data();
    const char* end = trimmed.data() + trimmed.size();
    std::from_chars_result res{};
    if (trimmed.size() > 2 && trimmed[0] == '0' && (trimmed[1] == 'x' || trimmed[1] == 'X')) {
        res = std::from_chars(begin + 2, end, parsed, 16);
    } else {
        res = std::from_chars(begin, end, parsed, 10);
    }
    if (res.ec == std::errc{} && res.ptr == end && parsed > 0u && parsed <= 281u) {
        return parsed;
    }
    return std::nullopt;
}

std::string formatKeyCombo(KeyCombo combo) {
    const auto normalized = combo.normalized();
    if (!normalized.isBound()) {
        return "None";
    }

    std::string out;
    if ((normalized.modifiers & ModifierFlags::Ctrl) != 0) {
        out += "Ctrl+";
    }
    if ((normalized.modifiers & ModifierFlags::Shift) != 0) {
        out += "Shift+";
    }
    if ((normalized.modifiers & ModifierFlags::Alt) != 0) {
        out += "Alt+";
    }

    if (const auto desc = findByDxScanCode(normalized.dxScanCode)) {
        out += desc->canonicalName;
        return out;
    }

    std::ostringstream oss;
    oss << "DIK_0x" << std::uppercase << std::hex << normalized.dxScanCode;
    out += oss.str();
    return out;
}

std::optional<KeyCombo> parseKeyCombo(std::string_view text) noexcept {
    auto remaining = trimAscii(text);
    if (remaining.empty()) {
        return std::nullopt;
    }
    if (ciEquals(remaining, "NONE") || ciEquals(remaining, "UNBOUND")) {
        return KeyCombo{InputDevice::Keyboard, 0, ModifierFlags::None};
    }

    std::uint8_t modifiers = ModifierFlags::None;
    while (true) {
        const auto plusPos = remaining.find('+');
        if (plusPos == std::string_view::npos) {
            break;
        }
        const auto prefix = trimAscii(remaining.substr(0, plusPos));
        const auto modBit = parseModifierToken(prefix);
        if (!modBit) {
            break;
        }
        modifiers = static_cast<std::uint8_t>(modifiers | *modBit);
        remaining = trimAscii(remaining.substr(plusPos + 1));
        if (remaining.empty()) {
            return std::nullopt;
        }
    }

    const auto dxScanCode = parseKeyName(remaining);
    if (!dxScanCode) {
        return std::nullopt;
    }
    return KeyCombo{
        .device = deviceFromDxScanCode(*dxScanCode),
        .dxScanCode = *dxScanCode,
        .modifiers = modifiers,
    };
}

}  // namespace keybind
