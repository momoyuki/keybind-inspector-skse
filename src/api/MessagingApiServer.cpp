#include "pch.h"

#include "api/MessagingApiServer.h"

#include <atomic>

namespace kbi::api {
namespace {

std::atomic<keybind::runtime::KeybindRegistry*> g_boundRegistry{nullptr};

std::uint32_t apiQueryConflicts(
    keybind::api::KeySpec key,
    std::uint8_t scope,
    const char* excludeModName,
    keybind::api::ConflictRecord* outBuffer,
    std::uint32_t capacity) {
    auto* registry = g_boundRegistry.load(std::memory_order_acquire);
    if (!registry) {
        return 0;
    }
    return registry->queryConflicts(key, scope, excludeModName, outBuffer, capacity);
}

std::uint8_t apiGetHighestSeverity(
    keybind::api::KeySpec key,
    std::uint8_t scope,
    const char* excludeModName) {
    auto* registry = g_boundRegistry.load(std::memory_order_acquire);
    if (!registry) {
        return static_cast<std::uint8_t>(keybind::api::ConflictSeverity::None);
    }
    return registry->getHighestSeverity(key, scope, excludeModName);
}

std::uint32_t apiGetFreeKeys(
    std::uint8_t device,
    std::uint8_t scope,
    std::uint32_t* outDxScanCodes,
    std::uint32_t capacity) {
    auto* registry = g_boundRegistry.load(std::memory_order_acquire);
    if (!registry) {
        return 0;
    }
    return registry->getFreeKeys(device, scope, outDxScanCodes, capacity);
}

bool apiRegisterModBinding(const keybind::api::RegisterBindingRequest* request) {
    auto* registry = g_boundRegistry.load(std::memory_order_acquire);
    if (!registry || !request) {
        return false;
    }
    return registry->registerDirectBinding(*request);
}

bool apiUnregisterModBinding(const char* bindingId) {
    auto* registry = g_boundRegistry.load(std::memory_order_acquire);
    if (!registry || !bindingId) {
        return false;
    }
    return registry->unregisterDirectBinding(bindingId);
}

std::uint64_t apiGetSnapshotGeneration() {
    auto* registry = g_boundRegistry.load(std::memory_order_acquire);
    if (!registry) {
        return 0;
    }
    return registry->snapshotGeneration();
}

keybind::api::InterfaceV1 g_interfaceV1{
    .version = keybind::api::kInterfaceVersion1,
    .structSize = sizeof(keybind::api::InterfaceV1),
    .queryConflicts = &apiQueryConflicts,
    .getHighestSeverity = &apiGetHighestSeverity,
    .getFreeKeys = &apiGetFreeKeys,
    .registerModBinding = &apiRegisterModBinding,
    .unregisterModBinding = &apiUnregisterModBinding,
    .getSnapshotGeneration = &apiGetSnapshotGeneration,
};

}  // namespace

void MessagingApiServer::bindRegistry(keybind::runtime::KeybindRegistry* registry) noexcept {
    g_boundRegistry.store(registry, std::memory_order_release);
}

keybind::api::InterfaceV1* MessagingApiServer::interfaceV1() noexcept {
    return &g_interfaceV1;
}

bool MessagingApiServer::handleMessage(
    const char* sender,
    std::uint32_t type,
    void* data,
    std::uint32_t dataLen) {
    if (type != keybind::api::kMessageRequestInterface) {
        return false;
    }
    if (!data || dataLen != sizeof(keybind::api::InterfaceExchange)) {
        logger::warn(
            "KeybindInspector: rejected malformed KBI1 request from '{}' (len={})",
            sender ? sender : "<unknown>",
            dataLen);
        return false;
    }

    auto* exchange = static_cast<keybind::api::InterfaceExchange*>(data);
    if (exchange->requestedVersion != keybind::api::kInterfaceVersion1) {
        logger::warn(
            "KeybindInspector: unsupported API version {} requested by '{}'",
            exchange->requestedVersion,
            sender ? sender : "<unknown>");
        return false;
    }

    exchange->interfaceV1 = &g_interfaceV1;
    logger::info(
        "KeybindInspector: provided InterfaceV1 to '{}'",
        sender ? sender : "<unknown>");
    return true;
}

}  // namespace kbi::api
