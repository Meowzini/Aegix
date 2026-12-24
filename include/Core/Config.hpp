#pragma once

#include <Core/Types.hpp>
#include <optional>

namespace Core {

struct Config {
    ProtectionMode mode{ProtectionMode::Standard};
    bool screenCaptureProtection{true};
    bool allowMonitorFallback{true};
    bool accessibilityProtection{false};
    bool syntheticInputProtection{false};
    bool protectedActionValidation{false};
};

struct WindowPolicy {
    std::optional<bool> screenCaptureProtection;
    std::optional<bool> syntheticInputProtection;
};

}
