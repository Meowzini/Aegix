#include <Core/Interfaces/IPlatformBackend.hpp>
#include <Core/Platform/Windows.hpp>
#include <dwmapi.h>

#include <map>
#include <optional>
#include <atomic>

namespace Core {
namespace {

constexpr DWORD excludeFromCapture = 0x00000011;
constexpr wchar_t identityProperty[] = L"Core.WindowIdentity.8B811F38-4B48-40CF-8A7E-B58852CAFCC9";

Status nativeError(const char* operation, DWORD code)
{
    return {code == ERROR_ACCESS_DENIED ? Error::PermissionRequired : Error::NativeFailure,
            code, operation};
}

Status wrongThread()
{
    return {Error::WrongThread, 0, "run window mutations on the owning Windows UI thread"};
}

Status invalidWindow()
{
    return {Error::InvalidWindow, ERROR_INVALID_WINDOW_HANDLE, "resolve registered HWND identity"};
}

HANDLE identity(WindowHandle id)
{
    return reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(id.id));
}

Status checkComposition()
{
    BOOL active = FALSE;
    const HRESULT result = DwmIsCompositionEnabled(&active);
    if (FAILED(result))
        return {Error::NativeFailure, static_cast<std::uint32_t>(result), "DwmIsCompositionEnabled"};
    if (!active)
        return {Error::Unsupported, 0, "DWM composition is unavailable or unreported by the host manifest"};
    return {};
}

Status checkExclusionSupport()
{
    OSVERSIONINFOEXW required{};
    required.dwOSVersionInfoSize = sizeof(required);
    required.dwMajorVersion = 10;
    required.dwBuildNumber = 19041;
    constexpr DWORD fields = VER_MAJORVERSION | VER_MINORVERSION | VER_BUILDNUMBER;
    auto conditions = VerSetConditionMask(0, VER_MAJORVERSION, VER_GREATER_EQUAL);
    conditions = VerSetConditionMask(conditions, VER_MINORVERSION, VER_GREATER_EQUAL);
    conditions = VerSetConditionMask(conditions, VER_BUILDNUMBER, VER_GREATER_EQUAL);
    if (VerifyVersionInfoW(&required, fields, conditions))
        return {};
    const auto error = GetLastError();
    if (error == ERROR_OLD_WIN_VERSION)
        return {Error::Unsupported, error, "verify Windows 10 build 19041 and host compatibility manifest"};
    return nativeError("VerifyVersionInfoW", error);
}

CapabilityState capabilityFor(const Status& status)
{
    if (status.code == Error::Unsupported)
        return CapabilityState::Unsupported;
    if (status.code == Error::PermissionRequired)
        return CapabilityState::PermissionRequired;
    return CapabilityState::Failed;
}

CaptureStatus captureFailure(const Status& status)
{
    return {CaptureMode::Unknown, capabilityFor(status), status, {}};
}

Status readAffinity(HWND window, DWORD& affinity)
{
    SetLastError(ERROR_SUCCESS);
    if (!GetWindowDisplayAffinity(window, &affinity))
        return nativeError("GetWindowDisplayAffinity", GetLastError());
    return {};
}

Status writeAffinity(HWND window, DWORD affinity)
{
    SetLastError(ERROR_SUCCESS);
    if (!SetWindowDisplayAffinity(window, affinity))
        return nativeError("SetWindowDisplayAffinity", GetLastError());
    return {};
}

CaptureStatus describeAffinity(DWORD affinity, const Status& fallback = {})
{
    switch (affinity) {
    case WDA_NONE:
        return {CaptureMode::None, CapabilityState::Supported, {}, {}};
    case WDA_MONITOR:
        return {CaptureMode::MonitorOnly, CapabilityState::PartiallySupported, {}, fallback};
    case excludeFromCapture: {
        const auto support = checkExclusionSupport();
        if (support.success())
            return {CaptureMode::Excluded, CapabilityState::Supported, {}, {}};
        return captureFailure(support);
    }
    default:
        return captureFailure({Error::VerificationFailed, ERROR_INVALID_DATA, "recognize Win32 display affinity"});
    }
}

struct InputCounters {
    std::atomic<std::uint64_t> keyboard{};
    std::atomic<std::uint64_t> mouse{};
};

class InputContext {
public:
    struct Entry {
        HANDLE identity{};
        std::shared_ptr<InputCounters> counters;
    };

    InputContext() { active_ = this; }
    ~InputContext()
    {
        if (keyboard_)
            UnhookWindowsHookEx(keyboard_);
        if (mouse_)
            UnhookWindowsHookEx(mouse_);
        active_ = nullptr;
    }

    Status start()
    {
        HMODULE module{};
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCWSTR>(&keyboardHook), &module))
            return nativeError("GetModuleHandleExW for input hooks", GetLastError());
        if (!keyboard_) {
            keyboard_ = SetWindowsHookExW(WH_KEYBOARD_LL, keyboardHook, module, 0);
            if (!keyboard_)
                return nativeError("SetWindowsHookExW keyboard", GetLastError());
        }
        if (!mouse_) {
            mouse_ = SetWindowsHookExW(WH_MOUSE_LL, mouseHook, module, 0);
            if (!mouse_)
                return nativeError("SetWindowsHookExW mouse", GetLastError());
        }
        return {};
    }

    Status stopIfIdle()
    {
        if (!windows.empty())
            return {};
        Status status;
        for (auto* hook : {&keyboard_, &mouse_}) {
            if (!*hook)
                continue;
            if (UnhookWindowsHookEx(*hook))
                *hook = nullptr;
            else if (status.success())
                status = nativeError("UnhookWindowsHookEx", GetLastError());
        }
        return status;
    }

    std::map<HWND, Entry> windows;

    void remove(HWND window, HANDLE expectedIdentity)
    {
        const auto entry = windows.find(window);
        if (entry != windows.end() && entry->second.identity == expectedIdentity)
            windows.erase(entry);
    }

private:
    Entry* target(HWND window)
    {
        const auto root = GetAncestor(window, GA_ROOT);
        const auto entry = windows.find(root);
        if (entry == windows.end() ||
            GetPropW(root, identityProperty) != entry->second.identity)
            return nullptr;
        return &entry->second;
    }

    static LRESULT CALLBACK keyboardHook(int code, WPARAM message, LPARAM data) noexcept
    {
        if (code == HC_ACTION && active_) {
            const auto& event = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(data);
            if (event.flags & (LLKHF_INJECTED | LLKHF_LOWER_IL_INJECTED)) {
                if (auto* entry = active_->target(GetForegroundWindow())) {
                    entry->counters->keyboard.fetch_add(1, std::memory_order_relaxed);
                    return 1;
                }
            }
        }
        return CallNextHookEx(nullptr, code, message, data);
    }

    static LRESULT CALLBACK mouseHook(int code, WPARAM message, LPARAM data) noexcept
    {
        if (message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL)
            return CallNextHookEx(nullptr, code, message, data);
        if (code == HC_ACTION && active_) {
            const auto& event = *reinterpret_cast<const MSLLHOOKSTRUCT*>(data);
            if (event.flags & (LLMHF_INJECTED | LLMHF_LOWER_IL_INJECTED)) {
                const auto capture = GetCapture();
                const auto window = capture ? capture : WindowFromPoint(event.pt);
                if (auto* entry = active_->target(window)) {
                    entry->counters->mouse.fetch_add(1, std::memory_order_relaxed);
                    return 1;
                }
            }
        }
        return CallNextHookEx(nullptr, code, message, data);
    }

    inline static thread_local InputContext* active_{};
    HHOOK keyboard_{};
    HHOOK mouse_{};
};

std::shared_ptr<InputContext> inputContext()
{
    thread_local std::weak_ptr<InputContext> existing;
    auto context = existing.lock();
    if (!context) {
        context = std::make_shared<InputContext>();
        existing = context;
    }
    return context;
}

class WindowsBackend final : public IPlatformBackend {
public:
    Platform platform() const noexcept override { return Platform::Windows; }

    Capability captureCapability() const override
    {
        const auto composition = checkComposition();
        if (!composition.success())
            return {Module::ScreenCapture, capabilityFor(composition), composition};
        const auto exclusion = checkExclusionSupport();
        const auto state = exclusion.success() ? CapabilityState::Supported
                                               : CapabilityState::PartiallySupported;
        return {Module::ScreenCapture, state, exclusion};
    }

    Capability inputCapability() const override
    {
        return {Module::Input, CapabilityState::PartiallySupported,
                {Error::None, 0, "filters flagged injected input for registered windows while the UI message loop is responsive"}};
    }

    Status configureInput(WindowHandle id, bool enforce) override
    {
        const auto entry = windows_.find(id.id);
        if (entry == windows_.end() || !live(id, entry->second))
            return invalidWindow();
        auto& window = entry->second;
        if (enforce) {
            if (!input_)
                input_ = inputContext();
            const auto started = input_->start();
            if (!started.success())
                return started;
            input_->windows.insert_or_assign(window.handle,
                InputContext::Entry{identity(id), window.inputCounters});
            window.filtering = true;
        } else {
            window.filtering = false;
            if (input_) {
                input_->remove(window.handle, identity(id));
                return input_->stopIfIdle();
            }
        }
        return {};
    }

    InputStatus inspectInput(WindowHandle id) const override
    {
        const auto entry = windows_.find(id.id);
        if (entry == windows_.end() || !live(id, entry->second))
            return {false, 0, 0, invalidWindow()};
        const auto& window = entry->second;
        return {window.filtering, window.inputCounters->keyboard.load(std::memory_order_relaxed),
                window.inputCounters->mouse.load(std::memory_order_relaxed), {}};
    }

    Status validateMutationThread() const override
    {
        if (!windows_.empty() && ownerThread_ != GetCurrentThreadId())
            return wrongThread();
        return {};
    }

    Status attach(WindowHandle id, NativeWindow native) override
    {
        if (!id || !native.token || native.platform != Platform::Windows)
            return invalidWindow();
        auto window = reinterpret_cast<HWND>(native.token);
        DWORD process = 0;
        const auto thread = GetWindowThreadProcessId(window, &process);
        if (!thread)
            return invalidWindow();
        if (process != GetCurrentProcessId())
            return {Error::ForeignWindow, ERROR_ACCESS_DENIED, "register a window owned by the current process"};
        if (GetAncestor(window, GA_ROOT) != window)
            return {Error::ChildWindow, ERROR_INVALID_PARAMETER, "register a top-level window"};
        if (thread != GetCurrentThreadId())
            return wrongThread();
        if (GetPropW(window, identityProperty))
            return {Error::AlreadyRegistered, ERROR_ALREADY_EXISTS, "claim the native window identity"};

        const auto entry = windows_.emplace(id.id, Window{window, {}, {}}).first;
        SetLastError(ERROR_SUCCESS);
        if (!SetPropW(window, identityProperty, identity(id))) {
            const auto error = GetLastError();
            windows_.erase(entry);
            return nativeError("SetPropW", error);
        }
        ownerThread_ = thread;
        return {};
    }

    Status detach(WindowHandle id) override
    {
        const auto entry = windows_.find(id.id);
        if (entry == windows_.end())
            return invalidWindow();
        if (input_) {
            input_->remove(entry->second.handle, identity(id));
            entry->second.filtering = false;
            const auto stopped = input_->stopIfIdle();
            if (!stopped.success())
                return stopped;
        }
        if (live(id, entry->second)) {
            const auto result = restore(id);
            if (!result.status.success())
                return result.status;
            SetLastError(ERROR_SUCCESS);
            if (RemovePropW(entry->second.handle, identityProperty) != identity(id))
                return nativeError("RemovePropW", GetLastError());
        }
        windows_.erase(entry);
        return {};
    }

    CaptureStatus inspect(WindowHandle id) const override
    {
        const auto entry = windows_.find(id.id);
        if (entry == windows_.end() || !live(id, entry->second))
            return captureFailure(invalidWindow());
        const auto composition = checkComposition();
        if (!composition.success())
            return captureFailure(composition);
        DWORD affinity{};
        const auto read = readAffinity(entry->second.handle, affinity);
        if (!read.success())
            return captureFailure(read);
        return describeAffinity(affinity, entry->second.fallback);
    }

    CaptureStatus exclude(WindowHandle id, bool allowFallback) override
    {
        const auto entry = windows_.find(id.id);
        if (entry == windows_.end() || !live(id, entry->second))
            return captureFailure(invalidWindow());
        const auto composition = checkComposition();
        if (!composition.success())
            return captureFailure(composition);

        auto& window = entry->second;
        DWORD current{};
        const auto read = readAffinity(window.handle, current);
        if (!read.success())
            return captureFailure(read);
        auto exclusion = checkExclusionSupport();
        if (exclusion.success())
            exclusion = setVerified(window, current, excludeFromCapture);
        if (exclusion.success()) {
            window.fallback = {};
            return describeAffinity(excludeFromCapture);
        }

        auto result = captureFailure(exclusion);
        if (allowFallback) {
            const auto fallback = setVerified(window, current, WDA_MONITOR);
            if (fallback.success()) {
                window.fallback = exclusion;
                return describeAffinity(WDA_MONITOR, exclusion);
            }
            result = captureFailure(fallback);
            result.fallbackReason = exclusion;
        }
        const auto cleanup = restore(id);
        if (!cleanup.status.success())
            result.cleanupStatus = cleanup.status;
        return result;
    }

    CaptureStatus restore(WindowHandle id) override
    {
        const auto entry = windows_.find(id.id);
        if (entry == windows_.end() || !live(id, entry->second))
            return captureFailure(invalidWindow());

        auto& window = entry->second;
        window.fallback = {};
        if (!window.original)
            return {CaptureMode::Unknown, CapabilityState::Supported, {}, {}};

        const auto affinity = *window.original;
        DWORD current{};
        const auto read = readAffinity(window.handle, current);
        if (!read.success() || current != affinity) {
            const auto written = writeAffinity(window.handle, affinity);
            if (!written.success())
                return captureFailure(written);
            const auto verified = readAffinity(window.handle, current);
            if (!verified.success())
                return captureFailure(verified);
            if (current != affinity)
                return captureFailure({Error::VerificationFailed, ERROR_INVALID_DATA,
                                       "verify restored display affinity"});
        }
        window.original.reset();
        return {CaptureMode::Unknown, CapabilityState::Supported, {}, {}};
    }

private:
    struct Window {
        HWND handle{};
        std::optional<DWORD> original;
        Status fallback;
        std::shared_ptr<InputCounters> inputCounters{std::make_shared<InputCounters>()};
        bool filtering{};
    };

    static bool live(WindowHandle id, const Window& window)
    {
        return GetPropW(window.handle, identityProperty) == identity(id);
    }

    static Status setVerified(Window& window, DWORD& current, DWORD target)
    {
        if (current == target)
            return {};

        const auto original = current;
        const auto written = writeAffinity(window.handle, target);
        if (!written.success())
            return written;
        if (!window.original)
            window.original = original;

        current = static_cast<DWORD>(-1);
        const auto read = readAffinity(window.handle, current);
        if (!read.success())
            return read;
        if (current != target)
            return {Error::VerificationFailed, ERROR_INVALID_DATA, "verify requested display affinity"};
        return {};
    }

    std::map<std::uint64_t, Window> windows_;
    std::shared_ptr<InputContext> input_;
    DWORD ownerThread_{};
};

}

std::unique_ptr<IPlatformBackend> makePlatformBackend()
{
    return std::make_unique<WindowsBackend>();
}

}
