#include "KeybindInspectorAPI.h"
#include "keybind/runtime/KeybindRegistry.h"

#include <array>
#include <cstring>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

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

void testPapyrusLifecycleAndDeduplication() {
    keybind::runtime::KeybindRegistry reg;
    const auto initialGen = reg.snapshotGeneration();

    // Passive MCM Helper entry for MyCoolMod on F7 (65)
    reg.setPassiveBindings({
        keybind::KeyBindingEntry{
            .id = "mcm_helper:mycoolmod:open",
            .modName = "MyCoolMod",
            .actionName = "Open Menu",
            .key = keybind::KeyCombo{keybind::InputDevice::Keyboard, 65u, keybind::ModifierFlags::None},
            .source = keybind::KeySourceType::McmHelper,
            .confidence = keybind::ConfidenceLevel::Exact,
            .scope = keybind::InputContextScope::Gameplay,
            .configPath = "MCM/Settings/MyCoolMod.ini",
        },
    });
    CHECK_TRUE(reg.snapshotGeneration() > initialGen);

    // Papyrus RegisterForKey on the same mod + key should collapse cleanly under McmHelper!
    reg.recordPapyrusRegisterKey(0x1001ull, "MyCoolMod", "MyCoolModScript", "MyCoolMod.esp", 65u);
    CHECK_EQ(reg.snapshot().size(), std::size_t{1});
    CHECK_TRUE(reg.snapshot().front().source == keybind::KeySourceType::McmHelper);

    // Papyrus RegisterForKey on a DIFFERENT key (F8 = 66) adds a live Papyrus entry
    reg.recordPapyrusRegisterKey(0x1001ull, "MyCoolMod", "MyCoolModScript", "MyCoolMod.esp", 66u);
    CHECK_EQ(reg.snapshot().size(), std::size_t{2});

    // UnregisterForKey removes only F8
    reg.recordPapyrusUnregisterKey(0x1001ull, 66u);
    CHECK_EQ(reg.snapshot().size(), std::size_t{1});

    // Another script registers F8 and F9, then UnregisterForAllKeys clears both
    reg.recordPapyrusRegisterKey(0x2002ull, "OtherQuestMod", "OtherScript", "Other.esp", 66u);
    reg.recordPapyrusRegisterKey(0x2002ull, "OtherQuestMod", "OtherScript", "Other.esp", 67u);
    CHECK_EQ(reg.snapshot().size(), std::size_t{3});

    reg.recordPapyrusUnregisterAllKeys(0x2002ull);
    CHECK_EQ(reg.snapshot().size(), std::size_t{1});

    // clearPapyrusBindings resets save-scoped Papyrus listeners on game reload
    reg.recordPapyrusRegisterKey(0x3003ull, "SaveMod", "SaveScript", "Save.esp", 68u);
    CHECK_EQ(reg.snapshot().size(), std::size_t{2});
    reg.clearPapyrusBindings();
    CHECK_EQ(reg.snapshot().size(), std::size_t{1});
}

void testDirectApiRegistrationAndQueryContract() {
    keybind::runtime::KeybindRegistry reg;

    reg.setControlMapBindings({
        keybind::KeyBindingEntry{
            .id = "vanilla:0:0:Quicksave",
            .modName = "Skyrim",
            .actionName = "Quicksave",
            .key = keybind::KeyCombo{keybind::InputDevice::Keyboard, 0x3Fu, keybind::ModifierFlags::None},
            .source = keybind::KeySourceType::VanillaControl,
            .confidence = keybind::ConfidenceLevel::Exact,
            .scope = keybind::InputContextScope::Gameplay,
            .configPath = "ControlMap (Gameplay)",
        },
    });

    const std::string longAction(200, 'A');
    const keybind::api::RegisterBindingRequest wheelerReq{
        .bindingId = "wheeler:open",
        .modName = "Wheeler",
        .actionName = longAction.c_str(),
        .key = keybind::api::KeySpec{0, 0, 0, 0x3Fu},
        .scope = static_cast<std::uint8_t>(keybind::api::ContextScope::Gameplay),
    };
    CHECK_TRUE(reg.registerDirectBinding(wheelerReq));

    // Invalid requests rejected cleanly
    CHECK_TRUE(!reg.registerDirectBinding({nullptr, "Mod", "Act", {0, 0, 0, 65}, 0}));
    CHECK_TRUE(!reg.registerDirectBinding({"id", "Mod", "Act", {0, 0, 0, 0}, 0}));

    // Query F5 excluding SlaveTats UI -> expects 2 conflicts (Wheeler Critical + Skyrim VanillaOverlap)
    const keybind::api::KeySpec f5Spec{
        static_cast<std::uint8_t>(keybind::api::Device::Keyboard),
        keybind::api::ModifierBits::None,
        0,
        0x3Fu,
    };
    const auto totalCount = reg.queryConflicts(
        f5Spec,
        static_cast<std::uint8_t>(keybind::api::ContextScope::Gameplay),
        "SlaveTats UI",
        nullptr,
        0);
    CHECK_EQ(totalCount, std::uint32_t{2});

    const auto highest = reg.getHighestSeverity(
        f5Spec,
        static_cast<std::uint8_t>(keybind::api::ContextScope::Gameplay),
        "SlaveTats UI");
    CHECK_EQ(highest, static_cast<std::uint8_t>(keybind::api::ConflictSeverity::Critical));

    // Excluding Wheeler leaves only VanillaOverlap
    const auto highestExcludingWheeler = reg.getHighestSeverity(
        f5Spec,
        static_cast<std::uint8_t>(keybind::api::ContextScope::Gameplay),
        "Wheeler");
    CHECK_EQ(
        highestExcludingWheeler,
        static_cast<std::uint8_t>(keybind::api::ConflictSeverity::VanillaOverlap));

    // Capacity=1 truncates cleanly without buffer overrun
    std::array<keybind::api::ConflictRecord, 1> singleBuf{};
    const auto written = reg.queryConflicts(
        f5Spec,
        static_cast<std::uint8_t>(keybind::api::ContextScope::Gameplay),
        "SlaveTats UI",
        singleBuf.data(),
        static_cast<std::uint32_t>(singleBuf.size()));
    CHECK_EQ(written, std::uint32_t{1});
    CHECK_TRUE(std::strcmp(singleBuf[0].modName, "Wheeler") == 0);
    CHECK_EQ(std::strlen(singleBuf[0].actionName), std::size_t{127});  // 128-byte char buffer null-terminated

    // Free keys query never recommends bound F5 (0x3F)
    std::array<std::uint32_t, 16> freeKeys{};
    const auto freeCount = reg.getFreeKeys(
        static_cast<std::uint8_t>(keybind::api::Device::Keyboard),
        static_cast<std::uint8_t>(keybind::api::ContextScope::Gameplay),
        freeKeys.data(),
        static_cast<std::uint32_t>(freeKeys.size()));
    CHECK_TRUE(freeCount > 0);
    for (std::uint32_t i = 0; i < freeCount; ++i) {
        CHECK_TRUE(freeKeys[i] != 0x3Fu);
    }

    // Unregistering Wheeler removes its DirectAPI entry
    CHECK_TRUE(reg.unregisterDirectBinding("wheeler:open"));
    CHECK_TRUE(!reg.unregisterDirectBinding("wheeler:open"));
    CHECK_EQ(
        reg.getHighestSeverity(
            f5Spec,
            static_cast<std::uint8_t>(keybind::api::ContextScope::Gameplay),
            "SlaveTats UI"),
        static_cast<std::uint8_t>(keybind::api::ConflictSeverity::VanillaOverlap));
}

void testConcurrentReadsAndWrites() {
    keybind::runtime::KeybindRegistry reg;
    std::thread writer([&]() {
        for (std::uint32_t i = 0; i < 100; ++i) {
            const auto code = 60u + (i % 8u);
            reg.recordPapyrusRegisterKey(1ull, "ThreadMod", "ThreadScript", "T.esp", code);
            if (i % 5u == 0u) {
                reg.recordPapyrusUnregisterKey(1ull, code);
            }
        }
    });
    std::thread reader([&]() {
        for (int i = 0; i < 100; ++i) {
            const auto snap = reg.snapshot();
            (void)snap;
            (void)reg.snapshotGeneration();
            (void)reg.getHighestSeverity({0, 0, 0, 65u}, 0, nullptr);
        }
    });
    writer.join();
    reader.join();
    CHECK_TRUE(reg.snapshotGeneration() > 1u);
}

}  // namespace

int main() {
    testPapyrusLifecycleAndDeduplication();
    testDirectApiRegistrationAndQueryContract();
    testConcurrentReadsAndWrites();

    if (g_failures != 0) {
        std::cerr << "RuntimeAndApiContractTests failed with " << g_failures << " error(s)\n";
        return 1;
    }
    return 0;
}
