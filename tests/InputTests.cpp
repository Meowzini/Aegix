#include <Core/Core.hpp>
#include <Core/Platform/Windows.hpp>

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <filesystem>
#include <fstream>

namespace {

void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

struct Window {
    HWND handle{};
    unsigned keyboard{};
    unsigned mouse{};

    ~Window()
    {
        if (handle)
            DestroyWindow(handle);
    }
};

LRESULT CALLBACK windowProc(HWND handle, UINT message, WPARAM key, LPARAM data)
{
    if (message == WM_NCCREATE) {
        const auto create = reinterpret_cast<CREATESTRUCTW*>(data);
        SetWindowLongPtrW(handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* state = reinterpret_cast<Window*>(GetWindowLongPtrW(handle, GWLP_USERDATA));
    if (state) {
        if (message == WM_KEYDOWN)
            ++state->keyboard;
        if (message == WM_LBUTTONDOWN)
            ++state->mouse;
    }
    return DefWindowProcW(handle, message, key, data);
}

void pump()
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(120);
    do {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_ALLINPUT);
    } while (std::chrono::steady_clock::now() < end);
}

void sendKeyboard()
{
    INPUT events[2]{};
    events[0].type = INPUT_KEYBOARD;
    events[0].ki.wVk = VK_F8;
    events[1] = events[0];
    events[1].ki.dwFlags = KEYEVENTF_KEYUP;
    require(SendInput(2, events, sizeof(INPUT)) == 2, "inject keyboard test events");
    pump();
}

void sendMouse()
{
    INPUT events[2]{};
    events[0].type = INPUT_MOUSE;
    events[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    events[1].type = INPUT_MOUSE;
    events[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    require(SendInput(2, events, sizeof(INPUT)) == 2, "inject mouse test events");
    pump();
}

int run()
{
    struct CursorRestore {
        POINT point{};
        CursorRestore() { GetCursorPos(&point); }
        ~CursorRestore() { SetCursorPos(point.x, point.y); }
    } cursor;

    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW cls{};
    cls.hInstance = instance;
    cls.lpfnWndProc = windowProc;
    cls.lpszClassName = L"Core.InputTests";
    require(RegisterClassW(&cls) != 0, "register input test class");
    Window protectedWindow;
    Window ordinaryWindow;
    protectedWindow.handle = CreateWindowExW(WS_EX_TOPMOST, cls.lpszClassName, L"Protected input test",
        WS_OVERLAPPEDWINDOW, 60, 60, 260, 160, nullptr, nullptr, instance, &protectedWindow);
    ordinaryWindow.handle = CreateWindowExW(WS_EX_TOPMOST, cls.lpszClassName, L"Ordinary input test",
        WS_OVERLAPPEDWINDOW, 360, 60, 260, 160, nullptr, nullptr, instance, &ordinaryWindow);
    require(protectedWindow.handle && ordinaryWindow.handle, "create input test windows");
    ShowWindow(protectedWindow.handle, SW_SHOW);
    ShowWindow(ordinaryWindow.handle, SW_SHOW);
    SetForegroundWindow(protectedWindow.handle);
    const auto focusDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (GetForegroundWindow() != protectedWindow.handle &&
           std::chrono::steady_clock::now() < focusDeadline)
        pump();
    if (GetForegroundWindow() != protectedWindow.handle) {
        std::cout << "SKIP: desktop focus could not be acquired\n";
        return 77;
    }

    Core::ProtectionManager manager;
    Core::Config config;
    config.screenCaptureProtection = false;
    config.syntheticInputProtection = true;
    require(manager.initialize(config).success(), "initialize input policy");
    unsigned blockedEvents{};
    manager.setEventCallback([&](const Core::SecurityEvent& event) {
        if (event.type == Core::EventType::SyntheticInputBlocked)
            ++blockedEvents;
    });
    const auto registration = manager.registerWindow(Core::Windows::window(protectedWindow.handle));
    require(registration.status.success(), "register input test window");
    POINT center{40, 60};
    require(ClientToScreen(protectedWindow.handle, &center), "locate protected client");
    require(SetCursorPos(center.x, center.y), "position pointer before installing the filter");
    pump();
    require(GetAncestor(WindowFromPoint(center), GA_ROOT) == protectedWindow.handle,
            "protected mouse test point is visible");
    require(manager.enable().success(), "enable input filtering");
    require(manager.inputStatus(registration.window).filtering, "filter installed");
    DWORD affinity{};
    require(GetWindowDisplayAffinity(protectedWindow.handle, &affinity) && affinity == WDA_NONE,
            "input filtering allows ordinary screenshots");

    sendKeyboard();
    require(protectedWindow.keyboard == 0, "reject injected keyboard events");
    require(manager.inputStatus(registration.window).blockedKeyboard == 2, "count both rejected keyboard edges");
    sendMouse();
    require(protectedWindow.mouse == 0, "reject injected mouse events");
    const auto blockedMouse = manager.inputStatus(registration.window).blockedMouse;
    if (blockedMouse < 2) {
        POINT actual{};
        GetCursorPos(&actual);
        throw std::runtime_error("count rejected mouse events: " + std::to_string(blockedMouse) +
            ", expected pointer " + std::to_string(center.x) + "," + std::to_string(center.y) +
            ", actual " + std::to_string(actual.x) + "," + std::to_string(actual.y));
    }
    require(manager.refresh().success() && blockedEvents == 1, "dispatch aggregated synthetic input events");

    SetForegroundWindow(ordinaryWindow.handle);
    pump();
    require(GetForegroundWindow() == ordinaryWindow.handle, "focus ordinary test window");
    sendKeyboard();
    require(ordinaryWindow.keyboard == 1, "allow injected keyboard in unrelated window");
    center = {40, 60};
    require(ClientToScreen(ordinaryWindow.handle, &center), "locate ordinary client");
    require(SetCursorPos(center.x, center.y), "position pointer on ordinary client");
    pump();
    sendMouse();
    require(ordinaryWindow.mouse == 1, "allow injected mouse in unrelated window");

    SetForegroundWindow(protectedWindow.handle);
    pump();
    require(GetForegroundWindow() == protectedWindow.handle, "refocus protected test window");
    Core::WindowPolicy exception;
    exception.syntheticInputProtection = false;
    require(manager.setWindowPolicy(registration.window, exception).success(), "authorize window automation");
    sendKeyboard();
    require(protectedWindow.keyboard == 1, "allow injected keyboard with explicit window exception");
    require(manager.setWindowPolicy(registration.window, {}).success(), "remove automation exception");
    sendKeyboard();
    require(protectedWindow.keyboard == 1, "restore injected input filtering");
    config.mode = Core::ProtectionMode::Monitor;
    require(manager.configure(config).success(), "enter monitor mode");
    sendKeyboard();
    require(protectedWindow.keyboard == 2, "monitor mode permits input");
    config.mode = Core::ProtectionMode::Standard;
    require(manager.configure(config).success(), "restore standard mode");
    require(manager.disable().success(), "disable input filtering");
    sendKeyboard();
    require(protectedWindow.keyboard == 3, "disable restores normal input delivery");
    require(manager.shutdown().success(), "release input hooks");
    std::cout << "PASS: injected keyboard and mouse filtering, app scope, window exception, monitor, disable and capture independence\n";
    return 0;
}

}

int main()
{
    wchar_t path[32768]{};
    const auto length = GetModuleFileNameW(nullptr, path, 32768);
    std::ofstream report;
    if (length && length < 32768)
        report.open(std::filesystem::path(path).parent_path() / "input-test-result.txt");
    try {
        const auto result = run();
        report << (result == 77 ? "SKIPPED: foreground focus unavailable" : "PASS") << '\n';
        return result;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        report << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
