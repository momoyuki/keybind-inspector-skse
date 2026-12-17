#include "keybind/KeyCode.h"

#include <array>
#include <cstdint>
#include <iostream>
#include <string_view>
#include <unordered_set>

namespace {

int g_failures = 0;

#define CHECK_TRUE(expr)                                                               \
    do {                                                                               \
        if (!(expr)) {                                                                 \
            std::cerr << __FILE__ << ":" << __LINE__ << " CHECK_TRUE failed: " #expr \
                      << "\n";                                                         \
            ++g_failures;                                                              \
        }                                                                              \
    } while (false)

#define CHECK_EQ(lhs, rhs)                                                           \
    do {                                                                             \
        const auto& lval = (lhs);                                                    \
        const auto& rval = (rhs);                                                    \
        if (!(lval == rval)) {                                                       \
            std::cerr << __FILE__ << ":" << __LINE__ << " CHECK_EQ failed: " #lhs    \
                      << " != " #rhs << "\n";                                        \
            ++g_failures;                                                            \
        }                                                                            \
    } while (false)

struct SlaveTatsOptionSpec {
    std::string_view label;
    std::uint32_t dxScanCode;
};

constexpr std::array<SlaveTatsOptionSpec, 71> kSlaveTatsUiHotkeys{{
    {"F1", 0x3B},        {"F2", 0x3C},      {"F3", 0x3D},      {"F4", 0x3E},
    {"F5", 0x3F},        {"F6", 0x40},      {"F7", 0x41},      {"F8", 0x42},
    {"F9", 0x43},        {"F10", 0x44},     {"F11", 0x57},     {"F12", 0x58},
    {"A", 0x1E},         {"B", 0x30},       {"C", 0x2E},       {"D", 0x20},
    {"E", 0x12},         {"F", 0x21},       {"G", 0x22},       {"H", 0x23},
    {"I", 0x17},         {"J", 0x24},       {"K", 0x25},       {"L", 0x26},
    {"M", 0x32},         {"N", 0x31},       {"O", 0x18},       {"P", 0x19},
    {"Q", 0x10},         {"R", 0x13},       {"S", 0x1F},       {"T", 0x14},
    {"U", 0x16},         {"V", 0x2F},       {"W", 0x11},       {"X", 0x2D},
    {"Y", 0x15},         {"Z", 0x2C},       {"0", 0x0B},       {"1", 0x02},
    {"2", 0x03},         {"3", 0x04},       {"4", 0x05},       {"5", 0x06},
    {"6", 0x07},         {"7", 0x08},       {"8", 0x09},       {"9", 0x0A},
    {"INSERT", 0xD2},    {"DELETE", 0xD3},  {"HOME", 0xC7},    {"END", 0xCF},
    {"PAGEUP", 0xC9},    {"PAGEDOWN", 0xD1},{"UP", 0xC8},      {"DOWN", 0xD0},
    {"LEFT", 0xCB},      {"RIGHT", 0xCD},   {"TILDE", 0x29},   {"BACKSLASH", 0x2B},
    {",", 0x33},         {".", 0x34},       {"/", 0x35},       {";", 0x27},
    {"'", 0x28},         {"[", 0x1A},       {"]", 0x1B},       {"-", 0x0C},
    {"=", 0x0D},         {"NUMPAD0", 0x52}, {"NUMPAD1", 0x4F},
}};

void testSlaveTatsUiKeysRoundTrip() {
    for (const auto& opt : kSlaveTatsUiHotkeys) {
        const auto desc = keybind::findByDxScanCode(opt.dxScanCode);
        CHECK_TRUE(desc.has_value());
        if (desc) {
            CHECK_EQ(desc->canonicalName, opt.label);
            CHECK_TRUE(desc->device == keybind::InputDevice::Keyboard);
        }
        const auto parsed = keybind::parseKeyName(opt.label);
        CHECK_TRUE(parsed.has_value());
        if (parsed) {
            CHECK_EQ(*parsed, opt.dxScanCode);
        }
    }

    // Remaining Numpad keys from SlaveTats UI
    CHECK_EQ(keybind::parseKeyName("NUMPAD2").value_or(0), 0x50u);
    CHECK_EQ(keybind::parseKeyName("NUMPAD3").value_or(0), 0x51u);
    CHECK_EQ(keybind::parseKeyName("NUMPAD4").value_or(0), 0x4Bu);
    CHECK_EQ(keybind::parseKeyName("NUMPAD5").value_or(0), 0x4Cu);
    CHECK_EQ(keybind::parseKeyName("NUMPAD6").value_or(0), 0x4Du);
    CHECK_EQ(keybind::parseKeyName("NUMPAD7").value_or(0), 0x47u);
    CHECK_EQ(keybind::parseKeyName("NUMPAD8").value_or(0), 0x48u);
    CHECK_EQ(keybind::parseKeyName("NUMPAD9").value_or(0), 0x49u);
}

void testWin32VkConversions() {
    // VK_F5 (0x74) <-> DXScanCode 0x3F
    CHECK_EQ(keybind::dxScanCodeFromWin32Vk(0x74).value_or(0), 0x3Fu);
    CHECK_EQ(keybind::win32VkFromDxScanCode(0x3F).value_or(0), 0x74u);

    // Letters 'A'..'Z' and digits '0'..'9'
    for (std::uint32_t vk = 'A'; vk <= 'Z'; ++vk) {
        const auto scan = keybind::dxScanCodeFromWin32Vk(vk);
        CHECK_TRUE(scan.has_value());
        if (scan) {
            CHECK_EQ(keybind::win32VkFromDxScanCode(*scan).value_or(0), vk);
        }
    }
    for (std::uint32_t vk = '0'; vk <= '9'; ++vk) {
        const auto scan = keybind::dxScanCodeFromWin32Vk(vk);
        CHECK_TRUE(scan.has_value());
        if (scan) {
            CHECK_EQ(keybind::win32VkFromDxScanCode(*scan).value_or(0), vk);
        }
    }

    // Arrows and Numpad
    CHECK_EQ(keybind::dxScanCodeFromWin32Vk(0x26).value_or(0), 0xC8u);  // VK_UP
    CHECK_EQ(keybind::dxScanCodeFromWin32Vk(0x28).value_or(0), 0xD0u);  // VK_DOWN
    CHECK_EQ(keybind::dxScanCodeFromWin32Vk(0x64).value_or(0), 0x4Bu);  // VK_NUMPAD4
    CHECK_EQ(keybind::win32VkFromDxScanCode(0x4B).value_or(0), 0x64u);

    // Generic VK modifiers map safely
    CHECK_EQ(keybind::dxScanCodeFromWin32Vk(0x10).value_or(0), 0x2Au);  // VK_SHIFT -> LSHIFT
    CHECK_EQ(keybind::dxScanCodeFromWin32Vk(0x11).value_or(0), 0x1Du);  // VK_CONTROL -> LCTRL
    CHECK_EQ(keybind::dxScanCodeFromWin32Vk(0x12).value_or(0), 0x38u);  // VK_MENU -> LALT
    CHECK_TRUE(!keybind::dxScanCodeFromWin32Vk(0).has_value());
}

void testKeyNameAliasesAndNumbers() {
    // Digit names resolve to digit scan codes, NOT scan codes 1..9!
    CHECK_EQ(keybind::parseKeyName("1").value_or(0), 0x02u);
    CHECK_EQ(keybind::parseKeyName("0").value_or(0), 0x0Bu);
    CHECK_EQ(keybind::parseKeyName("0x3F").value_or(0), 0x3Fu);
    CHECK_EQ(keybind::parseKeyName("63").value_or(0), 0x3Fu);
    CHECK_EQ(keybind::parseKeyName("  esc ").value_or(0), 0x01u);
    CHECK_EQ(keybind::parseKeyName("Del").value_or(0), 0xD3u);
    CHECK_EQ(keybind::parseKeyName("PgUp").value_or(0), 0xC9u);
    CHECK_EQ(keybind::parseKeyName("kp_4").value_or(0), 0x4Bu);
    CHECK_EQ(keybind::parseKeyName("LMB").value_or(0), 256u);
    CHECK_TRUE(!keybind::parseKeyName("").has_value());
    CHECK_TRUE(!keybind::parseKeyName("NotARealKey").has_value());
    CHECK_TRUE(!keybind::parseKeyName("999").has_value());
}

void testKeyComboFormatAndParse() {
    const auto f5 = keybind::parseKeyCombo("F5");
    CHECK_TRUE(f5.has_value());
    if (f5) {
        CHECK_EQ(f5->dxScanCode, 0x3Fu);
        CHECK_EQ(f5->modifiers, keybind::ModifierFlags::None);
        CHECK_EQ(keybind::formatKeyCombo(*f5), std::string("F5"));
    }

    const auto shiftF7 = keybind::parseKeyCombo("Shift+F7");
    CHECK_TRUE(shiftF7.has_value());
    if (shiftF7) {
        CHECK_EQ(shiftF7->dxScanCode, 0x41u);
        CHECK_EQ(shiftF7->modifiers, keybind::ModifierFlags::Shift);
        CHECK_EQ(keybind::formatKeyCombo(*shiftF7), std::string("Shift+F7"));
    }

    const auto ctrlAltNum4 = keybind::parseKeyCombo("  alt + Ctrl + Numpad4 ");
    CHECK_TRUE(ctrlAltNum4.has_value());
    if (ctrlAltNum4) {
        CHECK_EQ(ctrlAltNum4->dxScanCode, 0x4Bu);
        CHECK_EQ(ctrlAltNum4->modifiers,
            static_cast<std::uint8_t>(keybind::ModifierFlags::Ctrl | keybind::ModifierFlags::Alt));
        CHECK_EQ(keybind::formatKeyCombo(*ctrlAltNum4), std::string("Ctrl+Alt+NUMPAD4"));
    }

    const auto shiftNumpadPlus = keybind::parseKeyCombo("Shift+NUMPAD+");
    CHECK_TRUE(shiftNumpadPlus.has_value());
    if (shiftNumpadPlus) {
        CHECK_EQ(shiftNumpadPlus->dxScanCode, 0x4Eu);
        CHECK_EQ(shiftNumpadPlus->modifiers, keybind::ModifierFlags::Shift);
    }

    const auto noneCombo = keybind::parseKeyCombo("None");
    CHECK_TRUE(noneCombo.has_value());
    if (noneCombo) {
        CHECK_TRUE(!noneCombo->isBound());
        CHECK_EQ(keybind::formatKeyCombo(*noneCombo), std::string("None"));
    }

    const auto unboundCombo = keybind::parseKeyCombo("Unbound");
    CHECK_TRUE(unboundCombo.has_value() && !unboundCombo->isBound());

    CHECK_TRUE(!keybind::parseKeyCombo("").has_value());
    CHECK_TRUE(!keybind::parseKeyCombo("Shift+").has_value());
    CHECK_TRUE(!keybind::parseKeyCombo("Ctrl+InvalidKey").has_value());
}

void testDeviceClassificationAndLayout() {
    for (std::uint32_t code = 256; code <= 265; ++code) {
        CHECK_TRUE(keybind::deviceFromDxScanCode(code) == keybind::InputDevice::Mouse);
        CHECK_TRUE(keybind::findByDxScanCode(code).has_value());
    }
    for (std::uint32_t code = 266; code <= 281; ++code) {
        CHECK_TRUE(keybind::deviceFromDxScanCode(code) == keybind::InputDevice::Gamepad);
        CHECK_TRUE(keybind::findByDxScanCode(code).has_value());
    }
    CHECK_TRUE(keybind::deviceFromDxScanCode(0x3F) == keybind::InputDevice::Keyboard);
    CHECK_TRUE(keybind::isReservedSystemKey(0x01));  // ESCAPE
    CHECK_TRUE(keybind::isReservedSystemKey(0x29));  // TILDE
    CHECK_TRUE(keybind::isModifierScanCode(0x2A));   // LSHIFT
    CHECK_TRUE(!keybind::isReservedSystemKey(0x41)); // F7

    std::unordered_set<std::uint32_t> seenLayoutCodes;
    const auto layout = keybind::keyboardLayoutRows();
    CHECK_TRUE(!layout.empty());
    for (const auto& cell : layout) {
        CHECK_TRUE(seenLayoutCodes.insert(cell.dxScanCode).second);
        const auto desc = keybind::findByDxScanCode(cell.dxScanCode);
        CHECK_TRUE(desc.has_value());
        CHECK_TRUE(cell.widthUnits > 0.0F);
    }

    std::unordered_set<std::uint32_t> seenDescriptorCodes;
    for (const auto& desc : keybind::allKeyDescriptors()) {
        CHECK_TRUE(seenDescriptorCodes.insert(desc.dxScanCode).second);
    }
}

}  // namespace

int main() {
    testSlaveTatsUiKeysRoundTrip();
    testWin32VkConversions();
    testKeyNameAliasesAndNumbers();
    testKeyComboFormatAndParse();
    testDeviceClassificationAndLayout();

    if (g_failures != 0) {
        std::cerr << "KeyCodeTests failed with " << g_failures << " error(s)\n";
        return 1;
    }
    return 0;
}
