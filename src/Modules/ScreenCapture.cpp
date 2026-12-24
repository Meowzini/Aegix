#include "../Core/Internal.hpp"

namespace Core {
namespace {

class ScreenCaptureGuard final : public IScreenCaptureGuard {
public:
    explicit ScreenCaptureGuard(IPlatformBackend& backend) : backend_(backend) {}

    CaptureStatus inspect(WindowHandle id) const override
    {
        return backend_.inspect(id);
    }

    CaptureStatus apply(WindowHandle id, bool protect, bool fallback) override
    {
        if (protect)
            return backend_.exclude(id, fallback);
        return backend_.restore(id);
    }

private:
    IPlatformBackend& backend_;
};

}

std::unique_ptr<IScreenCaptureGuard> makeScreenCaptureGuard(IPlatformBackend& backend)
{
    return std::make_unique<ScreenCaptureGuard>(backend);
}

}
