#pragma once

#include <Core/WindowHandle.hpp>

namespace Core {

enum class AccessibilityPolicy { FullAccess, Restricted, SensitiveContentHidden, ProtectedControlsOnly };

class IAccessibilityGuard {
public:
    virtual ~IAccessibilityGuard() = default;
    [[nodiscard]] virtual Status configure(WindowHandle window, std::uint64_t control,
                                           AccessibilityPolicy policy) = 0;
};

}
