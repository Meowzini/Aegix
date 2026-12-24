#pragma once

#include <Core/WindowHandle.hpp>

namespace Core {

enum class InputClassification { HardwareCorrelated, Synthetic, AuthorizedAutomation, Unknown };

class IInputGuard {
public:
    virtual ~IInputGuard() = default;
    [[nodiscard]] virtual Status configure(WindowHandle window, bool enforce) = 0;
};

}
