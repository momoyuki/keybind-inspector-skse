#include "keybind/ConflictAnalyzer.h"

#include <cstdint>
#include <iostream>
#include <string>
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

keybind::KeyBindingEntry makeEntry(
    std::string id,
    std::string modName,
    std::string actionName,
    std::uint32_t dxScanCode,
    keybind::KeySourceType source,
    keybind::ConfidenceLevel confidence,
    keybind::InputContextScope scope = keybind::InputContextScope::Gameplay,
    std::uint8_t modifiers = keybind::ModifierFlags::None,
    keybind::InputDevice device = keybind::InputDevice::Keyboard) {
    return keybind::KeyBindingEntry{
        .id = std::move(id),
        .modName = std::move(modName),
        .actionName = std::move(actionName),
        .key = keybind::KeyCombo{device, dxScanCode, modifiers},
        .source = source,
        .confidence = confidence,
        .scope = scope,
        .configPath = {},
        .configKey = {},
        .disabled = false,
    };
}

void testF5QuickSaveOverlapProtection() {
    const std::vector<keybind::KeyBindingEntry> entries{
        makeEntry("vanilla.quicksave", "Skyrim (Vanilla)", "QuickSave", 0x3F,
            keybind::KeySourceType::VanillaControl, keybind::ConfidenceLevel::Exact,
            keybind::InputContextScope::Gameplay),
    };

    const keybind::KeyCombo f5{keybind::InputDevice::Keyboard, 0x3F, keybind::ModifierFlags::None};
    const auto findings = keybind::queryConflictsForKey(
        entries, f5, keybind::InputContextScope::Gameplay, "SlaveTats UI");

    CHECK_EQ(findings.size(), std::size_t{1});
    if (!findings.empty()) {
        CHECK_TRUE(findings[0].severity == keybind::ConflictSeverity::VanillaOverlap);
        CHECK_EQ(findings[0].entry.modName, std::string("Skyrim (Vanilla)"));
        CHECK_EQ(findings[0].entry.actionName, std::string("QuickSave"));
    }

    // Global analysis when a mod binds F5 over QuickSave
    const std::vector<keybind::KeyBindingEntry> withBadMod{
        entries[0],
        makeEntry("badmod.menu", "BadMod", "Open Menu", 0x3F,
            keybind::KeySourceType::McmHelper, keybind::ConfidenceLevel::Exact,
            keybind::InputContextScope::Gameplay),
    };
    const auto groups = keybind::analyzeAllConflicts(withBadMod);
    CHECK_EQ(groups.size(), std::size_t{1});
    if (!groups.empty()) {
        CHECK_TRUE(groups[0].highestSeverity == keybind::ConflictSeverity::VanillaOverlap);
        CHECK_EQ(groups[0].entries.size(), std::size_t{2});
    }
}

void testModVsModCriticalAndSelfExclusion() {
    const std::vector<keybind::KeyBindingEntry> entries{
        makeEntry("wheeler.open", "Wheeler", "Open Wheel", 0x41,
            keybind::KeySourceType::SksePluginKnown, keybind::ConfidenceLevel::Exact),
        makeEntry("slavetatsui.open", "SlaveTats UI", "Open Tattoo Menu", 0x41,
            keybind::KeySourceType::DirectApi, keybind::ConfidenceLevel::Exact),
    };

    // Another mod querying F7 sees both
    const keybind::KeyCombo f7{keybind::InputDevice::Keyboard, 0x41, keybind::ModifierFlags::None};
    const auto allFindings = keybind::queryConflictsForKey(
        entries, f7, keybind::InputContextScope::Gameplay, "OtherMod");
    CHECK_EQ(allFindings.size(), std::size_t{2});
    CHECK_TRUE(allFindings[0].severity == keybind::ConflictSeverity::Critical);

    // SlaveTats UI excludes itself case-insensitively
    const auto selfExcluded = keybind::queryConflictsForKey(
        entries, f7, keybind::InputContextScope::Gameplay, "slavetats ui");
    CHECK_EQ(selfExcluded.size(), std::size_t{1});
    if (!selfExcluded.empty()) {
        CHECK_EQ(selfExcluded[0].entry.modName, std::string("Wheeler"));
    }

    const auto groups = keybind::analyzeAllConflicts(entries);
    CHECK_EQ(groups.size(), std::size_t{1});
    if (!groups.empty()) {
        CHECK_TRUE(groups[0].highestSeverity == keybind::ConflictSeverity::Critical);
    }
}

void testPlainVsModifierComboAndDifferentModifiers() {
    const std::vector<keybind::KeyBindingEntry> entries{
        makeEntry("moda.f7", "ModA", "Action Plain", 0x41,
            keybind::KeySourceType::McmHelper, keybind::ConfidenceLevel::Exact,
            keybind::InputContextScope::Gameplay, keybind::ModifierFlags::None),
        makeEntry("modb.shift_f7", "ModB", "Action Shift", 0x41,
            keybind::KeySourceType::SksePluginKnown, keybind::ConfidenceLevel::Exact,
            keybind::InputContextScope::Gameplay, keybind::ModifierFlags::Shift),
    };

    const keybind::KeyCombo shiftF7{
        keybind::InputDevice::Keyboard, 0x41, keybind::ModifierFlags::Shift};
    const keybind::KeyCombo ctrlF7{
        keybind::InputDevice::Keyboard, 0x41, keybind::ModifierFlags::Ctrl};

    // Shift+F7 collides with plain F7 as Possible when treatPlainVsComboAsConflict = true
    const auto withOverlap = keybind::queryConflictsForKey(
        entries, shiftF7, keybind::InputContextScope::Gameplay, "ModB");
    CHECK_EQ(withOverlap.size(), std::size_t{1});
    if (!withOverlap.empty()) {
        CHECK_TRUE(withOverlap[0].severity == keybind::ConflictSeverity::Possible);
    }

    // Disabled plain-vs-combo check reports clean
    keybind::AnalyzerOptions opts;
    opts.treatPlainVsComboAsConflict = false;
    const auto withoutOverlap = keybind::queryConflictsForKey(
        entries, shiftF7, keybind::InputContextScope::Gameplay, "ModB", opts);
    CHECK_TRUE(withoutOverlap.empty());

    // Ctrl+F7 vs Shift+F7 (only ModB's Shift+F7 vs Ctrl+F7, ignoring ModA plain) does not clash
    const std::vector<keybind::KeyBindingEntry> comboOnly{entries[1]};
    const auto diffMod = keybind::queryConflictsForKey(
        comboOnly, ctrlF7, keybind::InputContextScope::Gameplay, "ModC");
    CHECK_TRUE(diffMod.empty());

    // Global analysis creates one Possible group for ModA (F7) + ModB (Shift+F7)
    const auto groups = keybind::analyzeAllConflicts(entries);
    CHECK_EQ(groups.size(), std::size_t{1});
    if (!groups.empty()) {
        CHECK_TRUE(groups[0].highestSeverity == keybind::ConflictSeverity::Possible);
        CHECK_EQ(groups[0].entries.size(), std::size_t{2});
    }
}

void testContextScopesAndSameModAndVanillaRules() {
    const std::vector<keybind::KeyBindingEntry> menuVsGameplay{
        makeEntry("menu.mod", "MenuMod", "Menu Action", 0x42,
            keybind::KeySourceType::McmHelper, keybind::ConfidenceLevel::Exact,
            keybind::InputContextScope::MenuOnly),
        makeEntry("game.mod", "GameMod", "Gameplay Action", 0x42,
            keybind::KeySourceType::McmHelper, keybind::ConfidenceLevel::Exact,
            keybind::InputContextScope::Gameplay),
    };
    CHECK_TRUE(keybind::analyzeAllConflicts(menuVsGameplay).empty());

    // Global collides with MenuOnly
    const std::vector<keybind::KeyBindingEntry> globalVsMenu{
        menuVsGameplay[0],
        makeEntry("global.mod", "GlobalOverlay", "Toggle", 0x42,
            keybind::KeySourceType::SksePluginKnown, keybind::ConfidenceLevel::Exact,
            keybind::InputContextScope::Global),
    };
    const auto globalGroups = keybind::analyzeAllConflicts(globalVsMenu);
    CHECK_EQ(globalGroups.size(), std::size_t{1});
    if (!globalGroups.empty()) {
        CHECK_TRUE(globalGroups[0].highestSeverity == keybind::ConflictSeverity::Critical);
    }

    // Same mod using the same key twice is SameModOrIgnored, not Critical
    const std::vector<keybind::KeyBindingEntry> sameMod{
        makeEntry("wheeler.a", "Wheeler", "Mode A", 0x40,
            keybind::KeySourceType::SksePluginKnown, keybind::ConfidenceLevel::Exact),
        makeEntry("wheeler.b", "wheeler", "Mode B", 0x40,
            keybind::KeySourceType::SksePluginKnown, keybind::ConfidenceLevel::Exact),
    };
    const auto sameModGroups = keybind::analyzeAllConflicts(sameMod);
    CHECK_EQ(sameModGroups.size(), std::size_t{1});
    if (!sameModGroups.empty()) {
        CHECK_TRUE(sameModGroups[0].highestSeverity == keybind::ConflictSeverity::SameModOrIgnored);
    }

    // Vanilla-vs-Vanilla is never reported as a conflict
    const std::vector<keybind::KeyBindingEntry> vanillaOnly{
        makeEntry("v.1", "Skyrim (Vanilla)", "Activate", 0x12,
            keybind::KeySourceType::VanillaControl, keybind::ConfidenceLevel::Exact),
        makeEntry("v.2", "Skyrim (Vanilla)", "Take All", 0x12,
            keybind::KeySourceType::VanillaControl, keybind::ConfidenceLevel::Exact),
    };
    CHECK_TRUE(keybind::analyzeAllConflicts(vanillaOnly).empty());
}

void testDeduplicationAndIgnoreLists() {
    const std::vector<keybind::KeyBindingEntry> raw{
        makeEntry("mcm.1", "MyMod", "Toggle", 0x41,
            keybind::KeySourceType::McmHelper, keybind::ConfidenceLevel::Exact),
        makeEntry("papyrus.1", "mymod", "OnKeyDown_0x41", 0x41,
            keybind::KeySourceType::PapyrusRegisterKey, keybind::ConfidenceLevel::High),
        makeEntry("unbound.1", "OtherMod", "Unbound", 0,
            keybind::KeySourceType::McmHelper, keybind::ConfidenceLevel::Exact),
        makeEntry("heur.1", "GuessMod", "iHotkey", 0x41,
            keybind::KeySourceType::SksePluginHeuristic, keybind::ConfidenceLevel::Heuristic),
    };

    const auto deduped = keybind::deduplicateBindings(raw);
    CHECK_EQ(deduped.size(), std::size_t{2});  // MyMod (MCM Helper) + GuessMod

    // Default query returns MyMod (Critical) and GuessMod (Possible)
    const keybind::KeyCombo f7{keybind::InputDevice::Keyboard, 0x41, keybind::ModifierFlags::None};
    const auto withHeuristic = keybind::queryConflictsForKey(
        raw, f7, keybind::InputContextScope::Gameplay);
    CHECK_EQ(withHeuristic.size(), std::size_t{2});
    CHECK_TRUE(withHeuristic[0].severity == keybind::ConflictSeverity::Critical);
    CHECK_TRUE(withHeuristic[1].severity == keybind::ConflictSeverity::Possible);

    // Filter out heuristic
    keybind::AnalyzerOptions opts;
    opts.includeHeuristic = false;
    const auto noHeuristic = keybind::queryConflictsForKey(
        raw, f7, keybind::InputContextScope::Gameplay, {}, opts);
    CHECK_EQ(noHeuristic.size(), std::size_t{1});

    // Ignore binding ID and ignored mod
    opts.ignoredBindingIds.insert("mcm.1");
    CHECK_TRUE(keybind::queryConflictsForKey(
        raw, f7, keybind::InputContextScope::Gameplay, {}, opts).empty());

    opts.ignoredBindingIds.clear();
    opts.ignoredMods.insert("MYMOD");
    CHECK_TRUE(keybind::queryConflictsForKey(
        raw, f7, keybind::InputContextScope::Gameplay, {}, opts).empty());

    // Ignore scan code
    opts.ignoredMods.clear();
    opts.ignoredScanCodes.insert(0x41);
    CHECK_TRUE(keybind::queryConflictsForKey(
        raw, f7, keybind::InputContextScope::Gameplay, {}, opts).empty());
}

}  // namespace

int main() {
    testF5QuickSaveOverlapProtection();
    testModVsModCriticalAndSelfExclusion();
    testPlainVsModifierComboAndDifferentModifiers();
    testContextScopesAndSameModAndVanillaRules();
    testDeduplicationAndIgnoreLists();

    if (g_failures != 0) {
        std::cerr << "ConflictAnalyzerTests failed with " << g_failures << " error(s)\n";
        return 1;
    }
    return 0;
}
