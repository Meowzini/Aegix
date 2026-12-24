#include <Core/Core.hpp>
#include <Core/Platform/Windows.hpp>

#include <array>
#include <string>

namespace {

constexpr wchar_t className[] = L"Core.WindowsDemo";

struct Demo {
    Core::ProtectionManager manager;
    std::array<HWND, 2> windows{};
    bool captureEnabled{false};
    unsigned clicks{};
    unsigned liveWindows{};
};

struct DemoWindow {
    Demo& demo;
    Core::WindowHandle registration;
};

void report(const Core::Status& status)
{
    if (!status.success()) {
        const auto line = "Core: " + status.operation + " (native error " +
                          std::to_string(status.nativeCode) + ")\n";
        OutputDebugStringA(line.c_str());
    }
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM key, LPARAM data)
{
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(data);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return TRUE;
    }
    auto* state = reinterpret_cast<DemoWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!state)
        return DefWindowProcW(window, message, key, data);

    switch (message) {
    case WM_CREATE:
        ++state->demo.liveWindows;
        return 0;
    case WM_KEYDOWN:
        if (key == 'P' && !(data & (1L << 30))) {
            state->demo.captureEnabled = !state->demo.captureEnabled;
            Core::Config config;
            config.screenCaptureProtection = state->demo.captureEnabled;
            config.syntheticInputProtection = true;
            report(state->demo.manager.configure(config));
            for (const auto peer : state->demo.windows) {
                if (peer && IsWindow(peer))
                    InvalidateRect(peer, nullptr, TRUE);
            }
            return 0;
        }
        break;
    case WM_LBUTTONDOWN:
        ++state->demo.clicks;
        InvalidateRect(window, nullptr, TRUE);
        return 0;
    case WM_ACTIVATE:
        InvalidateRect(window, nullptr, TRUE);
        break;
    case WM_DWMCOMPOSITIONCHANGED:
        report(state->demo.manager.refresh());
        InvalidateRect(window, nullptr, TRUE);
        break;
    case WM_PAINT: {
        const auto capture = state->demo.manager.captureStatus(state->registration);
        const wchar_t* label = L"Capture protection unavailable";
        if (!state->demo.captureEnabled)
            label = L"Automation input filtering enabled";
        else if (capture.applied == Core::CaptureMode::Excluded)
            label = L"Verified capture exclusion";
        else if (capture.applied == Core::CaptureMode::MonitorOnly)
            label = L"Verified WDA_MONITOR compatibility mode";
        PAINTSTRUCT paint{};
        const auto dc = BeginPaint(window, &paint);
        RECT bounds{};
        GetClientRect(window, &bounds);
        std::wstring content{label};
        content += L"\n\nReceived clicks: " + std::to_wstring(state->demo.clicks);
        content += L"\n\nScreenshots are allowed by default.\nPress P to toggle capture protection.";
        DrawTextW(dc, content.c_str(), -1, &bounds, DT_CENTER | DT_WORDBREAK);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_NCDESTROY:
        if (state->registration)
            report(state->demo.manager.unregisterWindow(state->registration));
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        if (--state->demo.liveWindows == 0)
            PostQuitMessage(0);
        break;
    default:
        break;
    }
    return DefWindowProcW(window, message, key, data);
}

HWND openWindow(HINSTANCE instance, DemoWindow& state, int x)
{
    const auto window = CreateWindowExW(0, className, L"Core", WS_OVERLAPPEDWINDOW,
                                        x, 120, 420, 240, nullptr, nullptr, instance, &state);
    if (window) {
        const auto registration = state.demo.manager.registerWindow(Core::Windows::window(window));
        state.registration = registration.window;
        report(registration.status);
        ShowWindow(window, SW_SHOW);
    }
    return window;
}

}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int)
{
    WNDCLASSW cls{};
    cls.lpfnWndProc = windowProc;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    cls.lpszClassName = className;
    if (!RegisterClassW(&cls))
        return 1;

    Demo demo;
    demo.manager.setEventCallback([](const Core::SecurityEvent& event) {
        if (event.severity != Core::Severity::Info)
            OutputDebugStringA("Core reported a protection warning or failure.\n");
    });
    Core::Config config;
    config.screenCaptureProtection = false;
    config.syntheticInputProtection = true;
    if (const auto init = demo.manager.initialize(config); !init.success()) {
        report(init);
        return 1;
    }
    report(demo.manager.enable());
    DemoWindow first{demo, {}};
    DemoWindow second{demo, {}};
    const auto firstWindow = openWindow(instance, first, 100);
    const auto secondWindow = openWindow(instance, second, 540);
    demo.windows = {firstWindow, secondWindow};
    if (!firstWindow && !secondWindow)
        return 1;

    MSG message{};
    BOOL status{};
    while ((status = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (IsWindow(firstWindow))
        DestroyWindow(firstWindow);
    if (IsWindow(secondWindow))
        DestroyWindow(secondWindow);
    const auto shutdown = demo.manager.shutdown();
    report(shutdown);
    return status == -1 || !shutdown.success() ? 1 : static_cast<int>(message.wParam);
}
