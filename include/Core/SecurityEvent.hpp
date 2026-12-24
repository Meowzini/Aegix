#pragma once

#include <Core/WindowHandle.hpp>
#include <chrono>
#include <functional>

namespace Core {

enum class EventType {
    ScreenProtectionEnabled,
    ScreenProtectionFailed,
    AccessibilityAccessRestricted,
    SyntheticInputDetected,
    SyntheticInputBlocked,
    UnauthorizedActionRejected,
    ProtectionCapabilityUnavailable,
    PermissionRequired,
    PolicyChanged
};
enum class Severity { Info, Warning, Error };
enum class RecommendedAction { None, InspectNativeError, ReviewCapabilities, ReviewPermissions };

struct SecurityEvent {
    std::chrono::system_clock::time_point timestamp;
    EventType type{};
    Severity severity{};
    Platform platform{Platform::Unknown};
    WindowHandle window;
    Module module{};
    Error error{Error::None};
    std::uint32_t nativeCode{};
    RecommendedAction recommendedAction{};
};

using EventCallback = std::function<void(const SecurityEvent&)>;

}
