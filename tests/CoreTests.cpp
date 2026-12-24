#include <Core/Core.hpp>

#include <atomic>
#include <iostream>
#include <map>
#include <stdexcept>
#include <thread>

namespace {

using namespace Core;

void require(bool condition, const char* explanation)
{
    if (!condition)
        throw std::runtime_error(explanation);
}

class FakeBackend final : public IPlatformBackend {
public:
    bool failDetach{};
    bool fallbackOnly{};
    std::map<std::uint64_t, CaptureMode> windows;

    Platform platform() const noexcept override { return Platform::Unknown; }

    Capability captureCapability() const override
    {
        return {Module::ScreenCapture, CapabilityState::Supported, {}};
    }

    Status validateMutationThread() const override { return {}; }

    Status attach(WindowHandle id, NativeWindow) override
    {
        windows[id.id] = CaptureMode::None;
        return {};
    }

    Status detach(WindowHandle id) override
    {
        if (failDetach)
            return {Error::NativeFailure, 5, "fake detach"};
        windows.erase(id.id);
        return {};
    }

    CaptureStatus inspect(WindowHandle id) const override
    {
        const auto mode = windows.at(id.id);
        if (mode == CaptureMode::MonitorOnly)
            return {mode, CapabilityState::PartiallySupported, {}, {Error::Unsupported, 0, "fake fallback"}};
        return {mode, CapabilityState::Supported, {}, {}};
    }

    CaptureStatus exclude(WindowHandle id, bool allowFallback) override
    {
        if (fallbackOnly && !allowFallback) {
            windows.at(id.id) = CaptureMode::None;
            return {CaptureMode::Unknown, CapabilityState::Unsupported,
                    {Error::Unsupported, 0, "fake exclusion"}, {}};
        }
        windows.at(id.id) = fallbackOnly ? CaptureMode::MonitorOnly : CaptureMode::Excluded;
        return inspect(id);
    }

    CaptureStatus restore(WindowHandle id) override
    {
        if (!windows.contains(id.id))
            return {CaptureMode::Unknown, CapabilityState::Failed, {Error::InvalidWindow, 0, "fake stale"}, {}};
        windows.at(id.id) = CaptureMode::None;
        return inspect(id);
    }
};

void lifecycleAndPolicy()
{
    auto backend = std::make_unique<FakeBackend>();
    auto* fake = backend.get();
    ProtectionManager manager(std::move(backend));
    require(manager.enable().code == Error::NotInitialized, "enable before initialization");
    require(manager.initialize().success(), "initialize");
    const auto first = manager.registerWindow({});
    require(first.window && first.status.success(), "register before enabling");
    require(manager.captureStatus(first.window).applied == CaptureMode::None, "initial affinity");
    require(manager.enable().success(), "enable");
    require(manager.captureStatus(first.window).applied == CaptureMode::Excluded, "protect existing window");
    const auto second = manager.registerWindow({});
    require(second.window && second.status.success(), "register while enabled");
    require(manager.captureStatus(second.window).applied == CaptureMode::Excluded, "protect new window");
    require(manager.setWindowPolicy(second.window, {false}).success(), "window override");
    require(manager.captureStatus(second.window).applied == CaptureMode::None, "only first remains protected");

    Config monitor;
    monitor.mode = ProtectionMode::Monitor;
    require(manager.configure(monitor).success(), "switch to monitor mode");
    require(manager.captureStatus(first.window).applied == CaptureMode::None, "monitor restores original");
    fake->windows.erase(second.window.id);
    require(manager.refresh().success(), "prune stale window");
    require(manager.unregisterWindow(second.window).code == Error::InvalidWindow, "stale id was pruned");
    fake->failDetach = true;
    require(manager.shutdown().code == Error::NativeFailure, "surface cleanup failure");
    fake->failDetach = false;
    require(manager.shutdown().success(), "retry cleanup");
    require(manager.shutdown().success(), "idempotent shutdown");
}

void fallbackAndEvents()
{
    auto backend = std::make_unique<FakeBackend>();
    backend->fallbackOnly = true;
    ProtectionManager manager(std::move(backend));
    std::vector<EventType> events;
    manager.setEventCallback([&](const SecurityEvent& event) {
        events.push_back(event.type);
        static_cast<void>(manager.capabilities());
        throw std::runtime_error("observer error is isolated");
    });
    require(manager.initialize().success(), "initialize with observer");
    require(manager.enable().success(), "enable fallback test");
    const auto result = manager.registerWindow({});
    require(result.window && result.status.success(), "fallback registration");
    require(manager.captureStatus(result.window).applied == CaptureMode::MonitorOnly, "monitor fallback applied");
    require(events.size() >= 4 && events.back() == EventType::ScreenProtectionEnabled,
            "emit capture success event outside manager lock");
    Config strict;
    strict.mode = ProtectionMode::Strict;
    strict.allowMonitorFallback = false;
    require(manager.configure(strict).code == Error::Unsupported, "fallback disabled");
    require(manager.captureStatus(result.window).applied == CaptureMode::None, "fallback removed");
    strict.allowMonitorFallback = true;
    strict.syntheticInputProtection = true;
    require(manager.configure(strict).code == Error::Unsupported, "deferred enforcement is reported");
    require(events.back() == EventType::ProtectionCapabilityUnavailable, "deferred module event");
    require(manager.shutdown().success(), "cleanup after partial success");
}

void concurrentInitialization()
{
    ProtectionManager manager(std::make_unique<FakeBackend>());
    std::atomic<int> initializations{};
    std::atomic<int> otherResults{};
    auto initialize = [&] {
        const auto status = manager.initialize();
        if (status.success())
            ++initializations;
        else if (status.code != Error::AlreadyInitialized)
            ++otherResults;
    };
    std::jthread first(initialize);
    std::jthread second(initialize);
    first.join();
    second.join();
    require(initializations == 1 && otherResults == 0, "exactly one concurrent initialization");
    require(manager.shutdown().success(), "concurrent initialization cleanup");
}

}

int main()
{
    try {
        lifecycleAndPolicy();
        fallbackAndEvents();
        concurrentInitialization();
        std::cout << "PASS: lifecycle, per-window policy, stale windows, retry, fallback, events and initialization\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
