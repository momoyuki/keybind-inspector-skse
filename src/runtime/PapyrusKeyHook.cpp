#include "pch.h"

#include "runtime/PapyrusKeyHook.h"

#include "keybind/scanners/ScannerCommon.h"

#include <array>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_set>

namespace kbi::runtime {
namespace {

enum class KeyHookOp : std::uint8_t {
    RegisterForKey = 0,
    UnregisterForKey = 1,
    UnregisterForAllKeys = 2,
};

struct ResolvedOwnerInfo {
    std::string modName;
    std::string scriptName;
    std::string configPath;
};

[[nodiscard]] std::string stripPluginExtension(std::string_view filename) {
    const auto p = keybind::scanners::pathFromUtf8(filename);
    const auto stem = keybind::scanners::pathToUtf8Generic(p.stem());
    return stem.empty() ? std::string(filename) : stem;
}

[[nodiscard]] std::string modNameFromForm(const RE::TESForm* form, std::string& outFile) {
    if (!form) {
        return {};
    }
    if (const auto* file = form->GetFile(0)) {
        const auto fileName = file->GetFilename();
        if (!fileName.empty()) {
            outFile = std::string(fileName);
            return stripPluginExtension(fileName);
        }
    }
    if (const auto* ownerFile = form->GetDescriptionOwnerFile()) {
        const auto fileName = ownerFile->GetFilename();
        if (!fileName.empty()) {
            outFile = std::string(fileName);
            return stripPluginExtension(fileName);
        }
    }
    return {};
}

[[nodiscard]] ResolvedOwnerInfo resolveOwnerInfo(
    const RE::BSScript::Variable& selfVar,
    RE::BSScript::Internal::VirtualMachine* vm) {
    ResolvedOwnerInfo info;
    if (!selfVar.IsObject()) {
        return info;
    }

    const auto obj = selfVar.GetObject();
    if (!obj) {
        return info;
    }

    if (const auto* typeInfo = obj->GetTypeInfo(); typeInfo && typeInfo->GetName()) {
        info.scriptName = typeInfo->GetName();
    }

    const auto handle = obj->GetHandle();
    auto* policy = vm ? vm->GetObjectHandlePolicy1() : nullptr;

    if (policy && policy->HandleIsType(RE::BGSBaseAlias::VMTYPEID, handle)) {
        if (const auto* alias = static_cast<const RE::BGSBaseAlias*>(
                policy->GetObjectForHandle(RE::BGSBaseAlias::VMTYPEID, handle));
            alias && alias->owningQuest) {
            info.modName = modNameFromForm(alias->owningQuest, info.configPath);
        }
    } else if (policy && policy->HandleIsType(RE::ActiveEffect::VMTYPEID, handle)) {
        if (const auto* effect = static_cast<const RE::ActiveEffect*>(
                policy->GetObjectForHandle(RE::ActiveEffect::VMTYPEID, handle))) {
            const RE::TESForm* sourceForm = effect->GetBaseObject();
            if (!sourceForm) {
                sourceForm = effect->spell;
            }
            info.modName = modNameFromForm(sourceForm, info.configPath);
        }
    } else {
        const auto formId = static_cast<RE::FormID>(handle & 0xFFFFFFFFu);
        if (formId != 0) {
            info.modName = modNameFromForm(RE::TESForm::LookupByID(formId), info.configPath);
        }
    }

    if (info.configPath.empty()) {
        info.configPath = info.scriptName.empty() ? "Papyrus VM" : ("Papyrus: " + info.scriptName);
    }
    return info;
}

class HookedKeyFunction final : public RE::BSScript::IFunction {
public:
    HookedKeyFunction(
        RE::BSTSmartPointer<RE::BSScript::IFunction> inner,
        KeyHookOp op,
        keybind::runtime::KeybindRegistry* registry) :
        inner_(std::move(inner)), op_(op), registry_(registry) {
        std::scoped_lock lock(wrappersMutex());
        liveWrappers().insert(this);
    }

    ~HookedKeyFunction() override {
        std::scoped_lock lock(wrappersMutex());
        liveWrappers().erase(this);
    }

    [[nodiscard]] static bool isWrapper(const RE::BSScript::IFunction* fn) {
        if (!fn) {
            return false;
        }
        std::scoped_lock lock(wrappersMutex());
        return liveWrappers().contains(fn);
    }

    [[nodiscard]] const RE::BSFixedString& GetName() const override {
        return inner_->GetName();
    }
    [[nodiscard]] const RE::BSFixedString& GetObjectTypeName() const override {
        return inner_->GetObjectTypeName();
    }
    [[nodiscard]] const RE::BSFixedString& GetStateName() const override {
        return inner_->GetStateName();
    }
    [[nodiscard]] RE::BSScript::TypeInfo GetReturnType() const override {
        return inner_->GetReturnType();
    }
    [[nodiscard]] std::uint32_t GetParamCount() const override {
        return inner_->GetParamCount();
    }
    void GetParam(
        std::uint32_t a_idx,
        RE::BSFixedString& a_nameOut,
        RE::BSScript::TypeInfo& a_typeOut) const override {
        inner_->GetParam(a_idx, a_nameOut, a_typeOut);
    }
    [[nodiscard]] std::uint32_t GetStackFrameSize() const override {
        return inner_->GetStackFrameSize();
    }
    [[nodiscard]] bool GetIsNative() const override {
        return inner_->GetIsNative();
    }
    [[nodiscard]] bool GetIsStatic() const override {
        return inner_->GetIsStatic();
    }
    [[nodiscard]] bool GetIsEmpty() const override {
        return inner_->GetIsEmpty();
    }
    [[nodiscard]] FunctionType GetFunctionType() const override {
        return inner_->GetFunctionType();
    }
    [[nodiscard]] std::uint32_t GetUserFlags() const override {
        return inner_->GetUserFlags();
    }
    [[nodiscard]] const RE::BSFixedString& GetDocString() const override {
        return inner_->GetDocString();
    }
    void InsertLocals(RE::BSScript::StackFrame* a_frame) override {
        inner_->InsertLocals(a_frame);
    }
    CallResult Call(
        const RE::BSTSmartPointer<RE::BSScript::Stack>& a_stack,
        RE::BSScript::ErrorLogger* a_logger,
        RE::BSScript::Internal::VirtualMachine* a_vm,
        bool a_callingFromTasklets) override {
        observeCall(a_stack, a_vm);
        return inner_->Call(a_stack, a_logger, a_vm, a_callingFromTasklets);
    }
    [[nodiscard]] const RE::BSFixedString& GetSourceFilename() const override {
        return inner_->GetSourceFilename();
    }
    bool TranslateIPToLineNumber(
        std::uint32_t a_indexPtr,
        std::uint32_t& a_lineNumberOut) const override {
        return inner_->TranslateIPToLineNumber(a_indexPtr, a_lineNumberOut);
    }
    bool GetVarNameForStackIndex(
        std::uint32_t a_idx,
        RE::BSFixedString& a_nameOut) const override {
        return inner_->GetVarNameForStackIndex(a_idx, a_nameOut);
    }
    [[nodiscard]] bool CanBeCalledFromTasklets() const override {
        return inner_->CanBeCalledFromTasklets();
    }
    void SetCallableFromTasklets(bool a_callable) override {
        inner_->SetCallableFromTasklets(a_callable);
    }

private:
    void observeCall(
        const RE::BSTSmartPointer<RE::BSScript::Stack>& stack,
        RE::BSScript::Internal::VirtualMachine* vm) const {
        if (!registry_ || !stack || !stack->top) {
            return;
        }
        const auto* frame = stack->top;
        if (!frame->self.IsObject()) {
            return;
        }
        const auto obj = frame->self.GetObject();
        if (!obj) {
            return;
        }
        const std::uint64_t ownerHandle = static_cast<std::uint64_t>(obj->GetHandle());

        if (op_ == KeyHookOp::UnregisterForAllKeys) {
            registry_->recordPapyrusUnregisterAllKeys(ownerHandle);
            return;
        }

        if (frame->size < 1 || !frame->parent) {
            return;
        }
        const std::uint32_t page = frame->GetPageForFrame();
        const auto& keyArg = frame->GetStackFrameVariable(0, page);
        if (!keyArg.IsInt()) {
            return;
        }
        const std::int32_t keyCode = keyArg.GetSInt();
        if (keyCode <= 0 || keyCode > 281) {
            return;
        }

        const auto scanCode = static_cast<std::uint32_t>(keyCode);
        if (op_ == KeyHookOp::UnregisterForKey) {
            registry_->recordPapyrusUnregisterKey(ownerHandle, scanCode);
            return;
        }

        auto owner = resolveOwnerInfo(frame->self, vm);
        registry_->recordPapyrusRegisterKey(
            ownerHandle,
            std::move(owner.modName),
            std::move(owner.scriptName),
            std::move(owner.configPath),
            scanCode);
    }

    RE::BSTSmartPointer<RE::BSScript::IFunction> inner_;
    KeyHookOp op_;
    keybind::runtime::KeybindRegistry* registry_{nullptr};

    static std::mutex& wrappersMutex() {
        static std::mutex mutex;
        return mutex;
    }

    static std::unordered_set<const RE::BSScript::IFunction*>& liveWrappers() {
        static std::unordered_set<const RE::BSScript::IFunction*> set;
        return set;
    }
};

[[nodiscard]] std::optional<KeyHookOp> classifyHookTarget(std::string_view fnName) noexcept {
    if (keybind::scanners::ciEquals(fnName, "RegisterForKey")) {
        return KeyHookOp::RegisterForKey;
    }
    if (keybind::scanners::ciEquals(fnName, "UnregisterForKey")) {
        return KeyHookOp::UnregisterForKey;
    }
    if (keybind::scanners::ciEquals(fnName, "UnregisterForAllKeys")) {
        return KeyHookOp::UnregisterForAllKeys;
    }
    return std::nullopt;
}

bool wrapSlotIfTarget(
    RE::BSTSmartPointer<RE::BSScript::IFunction>& slot,
    keybind::runtime::KeybindRegistry& registry) {
    if (!slot || HookedKeyFunction::isWrapper(slot.get())) {
        return false;
    }
    const char* rawName = slot->GetName().c_str();
    if (!rawName || rawName[0] == '\0') {
        return false;
    }
    const auto op = classifyHookTarget(rawName);
    if (!op) {
        return false;
    }
    slot = RE::make_smart<HookedKeyFunction>(slot, *op, &registry);
    return true;
}

}  // namespace

std::size_t PapyrusKeyHook::install(keybind::runtime::KeybindRegistry& registry) {
    auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
    if (!vm) {
        return 0;
    }

    static constexpr std::array<const char*, 4> kTargetClasses{
        "Form",
        "ActiveMagicEffect",
        "Alias",
        "SKI_ConfigBase",
    };

    std::size_t wrappedCount = 0;
    RE::BSSpinLockGuard lock(vm->typeInfoLock);
    for (const char* className : kTargetClasses) {
        const auto it = vm->objectTypeMap.find(RE::BSFixedString(className));
        if (it == vm->objectTypeMap.end() || !it->second) {
            continue;
        }
        auto* typeInfo = it->second.get();

        // Wrap unlinked native functions ONLY if the type hasn't been linked yet;
        // once linked, ObjectTypeInfo::data stores linked arrays instead.
        if (typeInfo->linkedValid == RE::BSScript::ObjectTypeInfo::LinkValidState::kNotLinked) {
            for (auto* node = typeInfo->GetUnlinkedFunctionIter(); node != nullptr;
                 node = node->next) {
                if (wrapSlotIfTarget(node->func, registry)) {
                    ++wrappedCount;
                }
            }
        } else if (typeInfo->IsLinkedValid()) {
            // Wrap linked member functions if the type is validly linked.
            auto* funcs = typeInfo->GetMemberFuncIter();
            const auto count = typeInfo->GetNumMemberFuncs();
            if (funcs) {
                for (std::uint32_t i = 0; i < count; ++i) {
                    if (wrapSlotIfTarget(funcs[i].func, registry)) {
                        ++wrappedCount;
                    }
                }
            }
        }
    }

    return wrappedCount;
}

}  // namespace kbi::runtime
