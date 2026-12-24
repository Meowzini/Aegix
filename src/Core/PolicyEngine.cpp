#include "Internal.hpp"

namespace Core {
namespace {

class PolicyEngine final : public IPolicyEngine {
public:
    bool protectsCapture(const Config& config, const WindowPolicy& window) const noexcept override
    {
        if (config.mode == ProtectionMode::Disabled || config.mode == ProtectionMode::Monitor)
            return false;
        return window.screenCaptureProtection.value_or(config.screenCaptureProtection);
    }
};

}

std::unique_ptr<IPolicyEngine> makePolicyEngine()
{
    return std::make_unique<PolicyEngine>();
}

}
