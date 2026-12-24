#include <Core/Interfaces/IPlatformBackend.hpp>

namespace Core {
namespace {

Status unsupported()
{
    return {Error::Unsupported, 0, "native window capture enforcement is unavailable"};
}

class UnsupportedBackend final : public IPlatformBackend {
public:
    Platform platform() const noexcept override
    {
#if defined(__APPLE__)
        return Platform::MacOS;
#else
        return Platform::Unknown;
#endif
    }

    Capability captureCapability() const override
    {
        return {Module::ScreenCapture, CapabilityState::Unsupported, unsupported()};
    }

    Status validateMutationThread() const override { return {}; }
    Status attach(WindowHandle, NativeWindow) override { return unsupported(); }
    Status detach(WindowHandle) override { return unsupported(); }

    CaptureStatus inspect(WindowHandle) const override
    {
        return {CaptureMode::Unknown, CapabilityState::Unsupported, unsupported(), {}};
    }

    CaptureStatus exclude(WindowHandle id, bool) override { return inspect(id); }
    CaptureStatus restore(WindowHandle id) override { return inspect(id); }
};

}

std::unique_ptr<IPlatformBackend> makePlatformBackend()
{
    return std::make_unique<UnsupportedBackend>();
}

}
