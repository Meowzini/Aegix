#pragma once

#include <Core/Export.hpp>
#include <Core/WindowHandle.hpp>
#include <memory>

namespace Core {

class IPlatformBackend {
public:
    virtual ~IPlatformBackend() = default;
    [[nodiscard]] virtual Platform platform() const noexcept = 0;
    [[nodiscard]] virtual Capability captureCapability() const = 0;
    [[nodiscard]] virtual Status validateMutationThread() const = 0;
    [[nodiscard]] virtual Status attach(WindowHandle id, NativeWindow native) = 0;
    [[nodiscard]] virtual Status detach(WindowHandle id) = 0;
    [[nodiscard]] virtual CaptureStatus inspect(WindowHandle id) const = 0;
    [[nodiscard]] virtual CaptureStatus exclude(WindowHandle id, bool allowFallback) = 0;
    [[nodiscard]] virtual CaptureStatus restore(WindowHandle id) = 0;

    [[nodiscard]] virtual Capability inputCapability() const
    {
        return {Module::Input, CapabilityState::Unsupported,
                {Error::Unsupported, 0, "input filtering backend is unavailable"}};
    }
    [[nodiscard]] virtual Status configureInput(WindowHandle, bool enforce)
    {
        if (enforce)
            return {Error::Unsupported, 0, "input filtering backend is unavailable"};
        return {};
    }
    [[nodiscard]] virtual InputStatus inspectInput(WindowHandle) const
    {
        return {false, 0, 0, {Error::Unsupported, 0, "input filtering backend is unavailable"}};
    }
};

CORE_EXPORT std::unique_ptr<IPlatformBackend> makePlatformBackend();

}
