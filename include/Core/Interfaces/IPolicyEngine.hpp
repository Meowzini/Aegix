#pragma once

#include <Core/Config.hpp>

namespace Core {

class IPolicyEngine {
public:
    virtual ~IPolicyEngine() = default;
    [[nodiscard]] virtual bool protectsCapture(const Config& config,
                                                const WindowPolicy& window) const noexcept = 0;
};

}
