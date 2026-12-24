#include "../Core/Internal.hpp"

namespace Core {
namespace {

class InputGuard final : public IInputGuard {
public:
    explicit InputGuard(IPlatformBackend& backend) : backend_(backend) {}

    Status configure(WindowHandle window, bool enforce) override
    {
        return backend_.configureInput(window, enforce);
    }

private:
    IPlatformBackend& backend_;
};

}

std::unique_ptr<IInputGuard> makeInputGuard(IPlatformBackend& backend)
{
    return std::make_unique<InputGuard>(backend);
}

}
