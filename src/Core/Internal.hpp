#pragma once

#include <Core/Core.hpp>
#include <Core/Interfaces/IScreenCapture.hpp>
#include <Core/Interfaces/IInput.hpp>
#include <mutex>

namespace Core {

class EventDispatcher {
public:
    void set(EventCallback callback);
    void publish(const std::vector<SecurityEvent>& events) const noexcept;

private:
    mutable std::mutex mutex_;
    std::shared_ptr<const EventCallback> callback_;
};

std::unique_ptr<IPolicyEngine> makePolicyEngine();
std::unique_ptr<IScreenCaptureGuard> makeScreenCaptureGuard(IPlatformBackend& backend);
std::unique_ptr<IInputGuard> makeInputGuard(IPlatformBackend& backend);
std::vector<Capability> detectCapabilities(const IPlatformBackend& backend);

}
