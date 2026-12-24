#include "Internal.hpp"

#include <atomic>
#include <map>

namespace Core {
namespace {

std::atomic<std::uint64_t> nextWindowId{1};

Status validateConfig(const Config& config)
{
    switch (config.mode) {
    case ProtectionMode::Disabled:
    case ProtectionMode::Monitor:
    case ProtectionMode::Standard:
    case ProtectionMode::Strict:
    case ProtectionMode::Custom:
        return {};
    }
    return {Error::InvalidConfig, 0, "validate protection mode"};
}

Status notInitialized()
{
    return {Error::NotInitialized, 0, "initialize ProtectionManager"};
}

Status unknownWindow()
{
    return {Error::InvalidWindow, 0, "find registered window"};
}

void keepFirstFailure(Status& result, const Status& candidate)
{
    if (result.success() && !candidate.success())
        result = candidate;
}

}

struct ProtectionManager::Impl {
    Impl(std::unique_ptr<IPlatformBackend> selectedBackend, std::unique_ptr<IPolicyEngine> selectedPolicy)
        : backend(selectedBackend ? std::move(selectedBackend) : makePlatformBackend()),
          policy(selectedPolicy ? std::move(selectedPolicy) : makePolicyEngine()),
          capture(makeScreenCaptureGuard(*backend)),
          input(makeInputGuard(*backend))
    {}

    using Events = std::vector<SecurityEvent>;

    void addEvent(Events& events, EventType type, Severity severity, WindowHandle window,
                  Module module, const Status& status = {},
                  RecommendedAction recommendation = RecommendedAction::None) const
    {
        events.push_back({std::chrono::system_clock::now(), type, severity, backend->platform(),
                          window, module, status.code, status.nativeCode, recommendation});
    }

    void addFailure(Events& events, WindowHandle window, const Status& status) const
    {
        switch (status.code) {
        case Error::Unsupported:
            addEvent(events, EventType::ProtectionCapabilityUnavailable, Severity::Warning, window,
                     Module::ScreenCapture, status, RecommendedAction::ReviewCapabilities);
            break;
        case Error::PermissionRequired:
            addEvent(events, EventType::PermissionRequired, Severity::Warning, window,
                     Module::ScreenCapture, status, RecommendedAction::ReviewPermissions);
            break;
        default:
            addEvent(events, EventType::ScreenProtectionFailed, Severity::Error, window,
                     Module::ScreenCapture, status, RecommendedAction::InspectNativeError);
            break;
        }
    }

    Status apply(WindowHandle id, const WindowPolicy& window, Events& events)
    {
        const bool filter = enabled && config.mode != ProtectionMode::Disabled &&
                            config.mode != ProtectionMode::Monitor &&
                            window.syntheticInputProtection.value_or(config.syntheticInputProtection);
        const auto inputResult = input->configure(id, filter);
        if (!inputResult.success() && inputResult.code != Error::InvalidWindow)
            addEvent(events, inputResult.code == Error::PermissionRequired ? EventType::PermissionRequired :
                     EventType::ProtectionCapabilityUnavailable, Severity::Warning, id, Module::Input,
                     inputResult, RecommendedAction::ReviewCapabilities);
        const auto observation = backend->inspectInput(id);
        if (observation.status.success()) {
            const auto blocked = observation.blockedKeyboard + observation.blockedMouse;
            auto& previous = reportedInput[id.id];
            if (blocked > previous) {
                addEvent(events, EventType::SyntheticInputDetected, Severity::Warning, id, Module::Input);
                addEvent(events, EventType::SyntheticInputBlocked, Severity::Warning, id, Module::Input);
            }
            previous = blocked;
        }
        const bool protect = enabled && policy->protectsCapture(config, window);
        const auto result = capture->apply(id, protect, config.allowMonitorFallback);
        if (!result.status.success()) {
            if (result.status.code != Error::InvalidWindow)
                addFailure(events, id, result.status);
            if (!result.cleanupStatus.success())
                addFailure(events, id, result.cleanupStatus);
        } else if (protect) {
            if (result.capability == CapabilityState::PartiallySupported)
                addFailure(events, id, result.fallbackReason);
            addEvent(events, EventType::ScreenProtectionEnabled, Severity::Info, id,
                     Module::ScreenCapture, result.fallbackReason);
        }
        auto status = result.status;
        keepFirstFailure(status, inputResult);
        return status;
    }

    Status applyAll(Events& events)
    {
        Status aggregate;
        for (auto entry = windows.begin(); entry != windows.end();) {
            const WindowHandle id{entry->first};
            const auto status = apply(id, entry->second, events);
            if (status.code == Error::InvalidWindow) {
                const auto detached = backend->detach(id);
                if (detached.success()) {
                    reportedInput.erase(id.id);
                    entry = windows.erase(entry);
                    continue;
                }
                keepFirstFailure(aggregate, detached);
            }
            keepFirstFailure(aggregate, status);
            ++entry;
        }
        return aggregate;
    }

    Status unavailableRequestedModules(Events& events) const
    {
        if (!enabled || config.mode == ProtectionMode::Disabled)
            return {};
        Status result;
        for (const auto& [module, requested] : {
                 std::pair{Module::Accessibility, config.accessibilityProtection},
                 std::pair{Module::Input, config.syntheticInputProtection &&
                     backend->inputCapability().state == CapabilityState::Unsupported},
                 std::pair{Module::Action, config.protectedActionValidation}}) {
            if (!requested)
                continue;
            const Status status{Error::Unsupported, 0, "requested module is unavailable"};
            addEvent(events, EventType::ProtectionCapabilityUnavailable, Severity::Warning, {},
                     module, status, RecommendedAction::ReviewCapabilities);
            keepFirstFailure(result, status);
        }
        return result;
    }

    Status update(Config* replacement, std::optional<bool> enable, bool announce, Events& events)
    {
        if (!initialized)
            return notInitialized();
        const auto thread = backend->validateMutationThread();
        if (!thread.success())
            return thread;
        if (replacement)
            config = *replacement;
        if (enable)
            enabled = *enable;
        if (announce)
            addEvent(events, EventType::PolicyChanged, Severity::Info, {}, Module::Policy);
        auto status = applyAll(events);
        keepFirstFailure(status, unavailableRequestedModules(events));
        return status;
    }

    mutable std::mutex mutex;
    std::unique_ptr<IPlatformBackend> backend;
    std::unique_ptr<IPolicyEngine> policy;
    std::unique_ptr<IScreenCaptureGuard> capture;
    std::unique_ptr<IInputGuard> input;
    EventDispatcher dispatcher;
    std::map<std::uint64_t, WindowPolicy> windows;
    std::map<std::uint64_t, std::uint64_t> reportedInput;
    Config config;
    bool initialized{};
    bool enabled{};
};

ProtectionManager::ProtectionManager() : ProtectionManager(makePlatformBackend()) {}

ProtectionManager::ProtectionManager(std::unique_ptr<IPlatformBackend> backend,
                                     std::unique_ptr<IPolicyEngine> policy)
    : impl_(std::make_unique<Impl>(std::move(backend), std::move(policy)))
{}

ProtectionManager::~ProtectionManager() noexcept
{
    try {
        impl_->dispatcher.set({});
        static_cast<void>(shutdown());
    } catch (...) {
    }
}

Status ProtectionManager::initialize(Config config)
{
    const auto valid = validateConfig(config);
    if (!valid.success())
        return valid;
    Impl::Events events;
    {
        const std::lock_guard lock(impl_->mutex);
        if (impl_->initialized)
            return {Error::AlreadyInitialized, 0, "initialize ProtectionManager"};
        impl_->config = config;
        impl_->initialized = true;
        impl_->addEvent(events, EventType::PolicyChanged, Severity::Info, {}, Module::Policy);
    }
    impl_->dispatcher.publish(events);
    return {};
}

Status ProtectionManager::configure(Config config)
{
    const auto valid = validateConfig(config);
    if (!valid.success())
        return valid;
    Impl::Events events;
    Status status;
    {
        const std::lock_guard lock(impl_->mutex);
        status = impl_->update(&config, std::nullopt, true, events);
    }
    impl_->dispatcher.publish(events);
    return status;
}

Status ProtectionManager::enable()
{
    Impl::Events events;
    Status status;
    {
        const std::lock_guard lock(impl_->mutex);
        status = impl_->update(nullptr, true, true, events);
    }
    impl_->dispatcher.publish(events);
    return status;
}

Status ProtectionManager::disable()
{
    Impl::Events events;
    Status status;
    {
        const std::lock_guard lock(impl_->mutex);
        status = impl_->update(nullptr, false, true, events);
    }
    impl_->dispatcher.publish(events);
    return status;
}

Status ProtectionManager::refresh()
{
    Impl::Events events;
    Status status;
    {
        const std::lock_guard lock(impl_->mutex);
        status = impl_->update(nullptr, std::nullopt, false, events);
    }
    impl_->dispatcher.publish(events);
    return status;
}

Status ProtectionManager::shutdown()
{
    Impl::Events events;
    Status status;
    {
        const std::lock_guard lock(impl_->mutex);
        if (!impl_->initialized)
            return {};
        const auto thread = impl_->backend->validateMutationThread();
        if (!thread.success())
            return thread;
        impl_->enabled = false;
        for (auto entry = impl_->windows.begin(); entry != impl_->windows.end();) {
            const WindowHandle id{entry->first};
            const auto detached = impl_->backend->detach(id);
            if (detached.success()) {
                impl_->reportedInput.erase(id.id);
                entry = impl_->windows.erase(entry);
            } else {
                impl_->addFailure(events, id, detached);
                keepFirstFailure(status, detached);
                ++entry;
            }
        }
        if (impl_->windows.empty()) {
            impl_->initialized = false;
            impl_->addEvent(events, EventType::PolicyChanged, Severity::Info, {}, Module::Policy);
        }
    }
    impl_->dispatcher.publish(events);
    return status;
}

Registration ProtectionManager::registerWindow(NativeWindow native, WindowPolicy policy)
{
    Impl::Events events;
    Registration result;
    {
        const std::lock_guard lock(impl_->mutex);
        if (!impl_->initialized)
            return {{}, notInitialized()};
        const auto thread = impl_->backend->validateMutationThread();
        if (!thread.success())
            return {{}, thread};
        const WindowHandle id{nextWindowId.fetch_add(1, std::memory_order_relaxed)};
        const auto entry = impl_->windows.emplace(id.id, policy).first;
        result.status = impl_->backend->attach(id, native);
        if (result.status.success()) {
            result.window = id;
            if (impl_->enabled)
                result.status = impl_->apply(id, policy, events);
        } else {
            impl_->windows.erase(entry);
            impl_->addFailure(events, {}, result.status);
        }
    }
    impl_->dispatcher.publish(events);
    return result;
}

Status ProtectionManager::unregisterWindow(WindowHandle window)
{
    Impl::Events events;
    Status status;
    {
        const std::lock_guard lock(impl_->mutex);
        if (!impl_->initialized)
            return notInitialized();
        if (!impl_->windows.contains(window.id))
            return unknownWindow();
        const auto thread = impl_->backend->validateMutationThread();
        if (!thread.success())
            return thread;
        status = impl_->backend->detach(window);
        if (status.success()) {
            impl_->windows.erase(window.id);
            impl_->reportedInput.erase(window.id);
        } else
            impl_->addFailure(events, window, status);
    }
    impl_->dispatcher.publish(events);
    return status;
}

Status ProtectionManager::setWindowPolicy(WindowHandle window, WindowPolicy policy)
{
    Impl::Events events;
    Status status;
    {
        const std::lock_guard lock(impl_->mutex);
        if (!impl_->initialized)
            return notInitialized();
        const auto entry = impl_->windows.find(window.id);
        if (entry == impl_->windows.end())
            return unknownWindow();
        const auto thread = impl_->backend->validateMutationThread();
        if (!thread.success())
            return thread;
        entry->second = policy;
        impl_->addEvent(events, EventType::PolicyChanged, Severity::Info, window, Module::Policy);
        status = impl_->apply(window, policy, events);
    }
    impl_->dispatcher.publish(events);
    return status;
}

CaptureStatus ProtectionManager::captureStatus(WindowHandle window) const
{
    const std::lock_guard lock(impl_->mutex);
    if (!impl_->initialized)
        return {CaptureMode::Unknown, CapabilityState::Failed, notInitialized(), {}};
    if (!impl_->windows.contains(window.id))
        return {CaptureMode::Unknown, CapabilityState::Failed, unknownWindow(), {}};
    return impl_->capture->inspect(window);
}

InputStatus ProtectionManager::inputStatus(WindowHandle window) const
{
    const std::lock_guard lock(impl_->mutex);
    if (!impl_->initialized)
        return {false, 0, 0, notInitialized()};
    if (!impl_->windows.contains(window.id))
        return {false, 0, 0, unknownWindow()};
    return impl_->backend->inspectInput(window);
}

std::vector<Capability> ProtectionManager::capabilities() const
{
    const std::lock_guard lock(impl_->mutex);
    return detectCapabilities(*impl_->backend);
}

void ProtectionManager::setEventCallback(EventCallback callback)
{
    impl_->dispatcher.set(std::move(callback));
}

void ProtectionManager::setEventListener(std::shared_ptr<ISecurityEventListener> listener)
{
    if (!listener) {
        setEventCallback({});
        return;
    }
    setEventCallback([listener = std::move(listener)](const SecurityEvent& event) {
        listener->onSecurityEvent(event);
    });
}

}
