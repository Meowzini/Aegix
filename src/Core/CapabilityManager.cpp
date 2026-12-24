#include "Internal.hpp"

namespace Core {

std::vector<Capability> detectCapabilities(const IPlatformBackend& backend)
{
    return {
        backend.captureCapability(),
        {Module::Accessibility, CapabilityState::Unsupported,
         {Error::Unsupported, 0, "AccessibilityGuard is unavailable in this SDK version"}},
        backend.inputCapability(),
        {Module::Action, CapabilityState::Unsupported,
         {Error::Unsupported, 0, "ActionGuard is unavailable in this SDK version"}}
    };
}

}
