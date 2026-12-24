#pragma once

#include <cstdint>
#include <string>

namespace Core {

enum class Platform { Unknown, Windows, MacOS };
enum class ProtectionMode { Disabled, Monitor, Standard, Strict, Custom };
enum class Module { ScreenCapture, Accessibility, Input, Action, Policy, Capability };
enum class CapabilityState { Supported, PartiallySupported, Unsupported, PermissionRequired, Failed };
enum class CaptureMode { None, MonitorOnly, Excluded, Unknown };

enum class Error {
    None,
    InvalidConfig,
    NotInitialized,
    AlreadyInitialized,
    InvalidWindow,
    ForeignWindow,
    ChildWindow,
    AlreadyRegistered,
    WrongThread,
    Unsupported,
    PermissionRequired,
    NativeFailure,
    VerificationFailed
};

struct Status {
    Error code{Error::None};
    std::uint32_t nativeCode{};
    std::string operation;

    [[nodiscard]] bool success() const noexcept { return code == Error::None; }
};

struct Capability {
    Module module{};
    CapabilityState state{CapabilityState::Unsupported};
    Status detail;
};

struct InputStatus {
    bool filtering{};
    std::uint64_t blockedKeyboard{};
    std::uint64_t blockedMouse{};
    Status status;
};

struct CaptureStatus {
    CaptureMode applied{CaptureMode::Unknown};
    CapabilityState capability{CapabilityState::Unsupported};
    Status status;
    Status fallbackReason;
    Status cleanupStatus{};
};

}
