#pragma once

#include <Core/WindowHandle.hpp>
#include <windows.h>

namespace Core::Windows {

[[nodiscard]] inline NativeWindow window(HWND handle) noexcept
{
    return {Platform::Windows, reinterpret_cast<std::uintptr_t>(handle)};
}

}
