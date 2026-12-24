#include <Core/Core.hpp>
#include <Core/Platform/Windows.hpp>

#include <dwmapi.h>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace {

using namespace Core;

constexpr auto markerColor = RGB(31, 177, 213);

void require(bool condition, const char* explanation)
{
    if (!condition)
        throw std::runtime_error(explanation);
}

class TestWindow {
public:
    explicit TestWindow(HWND parent = nullptr)
        : window_(CreateWindowExW(0, L"STATIC", L"Core integration",
                                  parent ? WS_CHILD : WS_OVERLAPPEDWINDOW,
                                  40, 40, 300, 150, parent, nullptr, GetModuleHandleW(nullptr), nullptr))
    {
        if (window_ && !parent)
            ShowWindow(window_, SW_SHOWNOACTIVATE);
    }

    ~TestWindow() { destroy(); }

    HWND get() const { return window_; }

    void destroy()
    {
        if (window_) {
            DestroyWindow(window_);
            window_ = nullptr;
        }
    }

private:
    HWND window_;
};

DWORD affinity(HWND window)
{
    DWORD value{};
    require(GetWindowDisplayAffinity(window, &value) != FALSE, "read actual Win32 affinity");
    return value;
}

LRESULT CALLBACK markerWindowProc(HWND window, UINT message, WPARAM key, LPARAM data)
{
    if (message != WM_PAINT)
        return DefWindowProcW(window, message, key, data);
    PAINTSTRUCT paint{};
    const auto dc = BeginPaint(window, &paint);
    const auto brush = CreateSolidBrush(markerColor);
    if (brush) {
        FillRect(dc, &paint.rcPaint, brush);
        DeleteObject(brush);
    }
    EndPaint(window, &paint);
    return 0;
}

COLORREF readDesktopPixel(POINT location)
{
    const auto screen = GetDC(nullptr);
    if (!screen)
        return CLR_INVALID;
    const auto sample = CreateCompatibleDC(screen);
    const auto bitmap = CreateCompatibleBitmap(screen, 1, 1);
    COLORREF color = CLR_INVALID;
    if (sample && bitmap) {
        const auto previous = SelectObject(sample, bitmap);
        if (previous && previous != HGDI_ERROR) {
            if (BitBlt(sample, 0, 0, 1, 1, screen, location.x, location.y, SRCCOPY | CAPTUREBLT))
                color = GetPixel(sample, 0, 0);
            SelectObject(sample, previous);
        }
    }
    if (bitmap)
        DeleteObject(bitmap);
    if (sample)
        DeleteDC(sample);
    ReleaseDC(nullptr, screen);
    return color;
}

int testDesktopCapture()
{
    struct DesktopMarker {
        HWND window;
        ~DesktopMarker() { if (window) DestroyWindow(window); }
    };

    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW cls{};
    cls.lpfnWndProc = markerWindowProc;
    cls.hInstance = instance;
    cls.lpszClassName = L"Core.CaptureTestMarker";
    require(RegisterClassW(&cls) != 0, "register desktop marker window class");
    const DesktopMarker marker{CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                               cls.lpszClassName, L"", WS_POPUP,
                                               20, 20, 64, 64, nullptr, nullptr, instance, nullptr)};
    if (!marker.window) {
        std::cout << "SKIP: desktop marker window could not be created\n";
        return 77;
    }
    ShowWindow(marker.window, SW_SHOWNOACTIVATE);
    UpdateWindow(marker.window);
    POINT center{32, 32};
    require(ClientToScreen(marker.window, &center) != FALSE, "locate desktop marker");
    DwmFlush();
    if (readDesktopPixel(center) != markerColor) {
        std::cout << "SKIP: the test marker was not visible to GDI desktop capture\n";
        return 77;
    }

    ProtectionManager manager;
    require(manager.initialize().success(), "initialize desktop capture test");
    const auto registered = manager.registerWindow(Windows::window(marker.window));
    require(registered.status.success(), "register desktop marker");
    require(manager.enable().success(), "protect desktop marker");
    DwmFlush();
    const auto protectedPixel = readDesktopPixel(center);
    require(protectedPixel != CLR_INVALID, "read a pixel from the protected desktop");
    require(protectedPixel != markerColor, "protected desktop capture omitted the marker color");
    const auto capture = manager.captureStatus(registered.window);
    require(capture.status.success() &&
                (capture.applied == CaptureMode::Excluded || capture.applied == CaptureMode::MonitorOnly),
            "verified mode during desktop capture");
    require(manager.disable().success(), "remove desktop marker protection");
    DwmFlush();
    require(readDesktopPixel(center) == markerColor, "desktop capture shows the marker after restoration");
    require(manager.shutdown().success(), "shutdown desktop capture test");
    std::cout << "PASS: GDI desktop capture hid the test marker with affinity 0x"
              << std::hex << (capture.applied == CaptureMode::Excluded ? 0x11 : 0x01)
              << " and showed it again after restoration\n";
    return 0;
}

int testWindows(bool expectMonitor)
{
    BOOL composed = FALSE;
    if (FAILED(DwmIsCompositionEnabled(&composed)) || !composed) {
        std::cout << "SKIP: DWM desktop composition is unavailable\n";
        return 77;
    }
    TestWindow first;
    TestWindow second;
    if (!first.get() || !second.get()) {
        std::cout << "SKIP: desktop windows could not be created (" << GetLastError() << ")\n";
        return 77;
    }
    TestWindow child(first.get());
    require(child.get() != nullptr, "create child control");

    ProtectionManager manager;
    require(manager.initialize().success(), "initialize");
    require(manager.registerWindow(Windows::window(child.get())).status.code == Error::ChildWindow, "reject child control");
    const auto desktopStatus = manager.registerWindow(Windows::window(GetDesktopWindow())).status;
    require(desktopStatus.code == Error::ForeignWindow || desktopStatus.code == Error::InvalidWindow,
            "reject system desktop window");
    const auto initial = affinity(first.get());
    require(SetWindowDisplayAffinity(second.get(), WDA_MONITOR) != FALSE,
            "set a preexisting application affinity");
    const auto registered = manager.registerWindow(Windows::window(first.get()));
    require(registered.status.success(), "register native window");
    require(manager.registerWindow(Windows::window(first.get())).status.code == Error::AlreadyRegistered,
            "reject duplicate registration");
    ProtectionManager otherManager;
    require(otherManager.initialize().success(), "initialize competing manager");
    require(otherManager.registerWindow(Windows::window(first.get())).status.code == Error::AlreadyRegistered,
            "reject a second manager on the same HWND");

    Status wrongThread;
    std::jthread worker([&] { wrongThread = manager.enable(); });
    worker.join();
    require(wrongThread.code == Error::WrongThread, "reject mutation from another thread");
    const auto enabled = manager.enable();
    if (!enabled.success())
        std::cerr << enabled.operation << " failed with native code " << enabled.nativeCode << '\n';
    require(enabled.success(), "enable native protection");
    const auto current = affinity(first.get());
    require(current == 0x11 || current == WDA_MONITOR, "verified native protection is active");
    if (expectMonitor)
        require(current == WDA_MONITOR, "legacy application manifest selects native monitor fallback");
    const auto capture = manager.captureStatus(registered.window);
    require(capture.status.success(), "query capture state");
    require(capture.applied == (current == 0x11 ? CaptureMode::Excluded : CaptureMode::MonitorOnly),
            "SDK status agrees with Win32");

    const auto later = manager.registerWindow(Windows::window(second.get()));
    require(later.status.success() && affinity(second.get()) == current, "apply immediately to new window");
    require(manager.setWindowPolicy(registered.window, {false}).success(), "change native window policy");
    require(affinity(first.get()) == initial, "restore first window's original affinity");
    second.destroy();
    require(manager.captureStatus(later.window).status.code == Error::InvalidWindow, "detect destroyed HWND");
    require(manager.refresh().success(), "prune destroyed HWND");
    TestWindow replacement;
    require(replacement.get() != nullptr, "create replacement HWND");
    const auto replacementId = manager.registerWindow(Windows::window(replacement.get()));
    require(replacementId.status.success() && replacementId.window != later.window, "register recreated window");
    require(affinity(replacement.get()) == current, "protect recreated window");

    TestWindow baseline;
    require(baseline.get() != nullptr, "create baseline window");
    require(SetWindowDisplayAffinity(baseline.get(), WDA_MONITOR) != FALSE, "set baseline affinity");
    const auto baselineRegistration = manager.registerWindow(Windows::window(baseline.get()));
    require(baselineRegistration.status.success(), "register window with preexisting affinity");
    if (expectMonitor) {
        Config noFallback;
        noFallback.allowMonitorFallback = false;
        require(manager.configure(noFallback).code == Error::Unsupported, "reject unavailable exclusion");
        require(affinity(replacement.get()) == WDA_NONE, "remove SDK-owned fallback when disabled by policy");
        require(affinity(baseline.get()) == WDA_MONITOR, "retain host-owned affinity on exclusion failure");
    }
    require(manager.disable().success(), "disable capture protection");
    require(affinity(baseline.get()) == WDA_MONITOR, "restore preexisting nonzero affinity");
    require(affinity(replacement.get()) == WDA_NONE, "restore replacement window on disable");
    require(manager.shutdown().success(), "shutdown");
    require(otherManager.registerWindow(Windows::window(first.get())).status.success(),
            "release native registration on shutdown");
    require(otherManager.shutdown().success(), "shutdown competing manager");
    std::cout << "PASS: native affinity 0x" << std::hex << current
              << ", multiple windows, recreation, ownership, UI thread and baseline restoration\n";
    return 0;
}

}

int main(int argc, char** argv)
{
    try {
        const std::string_view option = argc == 2 ? argv[1] : "";
        if (option == "--desktop-capture")
            return testDesktopCapture();
        return testWindows(option == "--expect-monitor");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
