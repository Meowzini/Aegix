#pragma once

#include <Core/WindowHandle.hpp>

namespace Core {

class IScreenCaptureGuard {
public:
    virtual ~IScreenCaptureGuard() = default;
    [[nodiscard]] virtual CaptureStatus inspect(WindowHandle id) const = 0;
    [[nodiscard]] virtual CaptureStatus apply(WindowHandle id, bool protect, bool fallback) = 0;
};

}
