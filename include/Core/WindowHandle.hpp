#pragma once

#include <Core/Types.hpp>

namespace Core {

struct WindowHandle {
    std::uint64_t id{};
    [[nodiscard]] explicit operator bool() const noexcept { return id != 0; }
    friend bool operator==(const WindowHandle&, const WindowHandle&) = default;
};

struct NativeWindow {
    Platform platform{Platform::Unknown};
    std::uintptr_t token{};
};

struct Registration {
    WindowHandle window;
    Status status;
};

}
