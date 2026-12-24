# SDK integration

Link the SDK from a compatible C++ toolchain. Static and DLL builds use the same header API. Keep the compiler and C++ runtime compatible across a DLL boundary because the API uses standard-library types.

```cmake
set(CORE_BUILD_EXAMPLES OFF CACHE BOOL "")
add_subdirectory(Core)
target_link_libraries(MyDesktopApp PRIVATE Core::Core)
```

Embed the Windows 10 `supportedOS` GUID from the demo manifest in the host executable. Merge this entry into the application's existing manifest. Windows applies the compatibility context to version checks from both the host and the DLL. With a manifest that leaves exclusion unverified, the SDK can fall back to `WDA_MONITOR` when composition is available and the policy permits it. [Windows application compatibility manifest](https://learn.microsoft.com/en-us/windows/win32/sysinfo/targeting-your-application-at-windows-8-1)

## Window lifecycle

1. Create the manager and optionally install an event callback or listener before initialization.
2. Call `initialize(config)` and check its status. Call `enable()` to apply the selected policy to registered windows.
3. Register each owned top-level HWND on its UI thread before displaying sensitive content. Pass `Windows::window(hwnd)` from `Core/Platform/Windows.hpp`. One manager covers windows on one UI thread. For multiple UI threads, use one manager on each.
4. Save `Registration::window` whenever it is valid. A valid identifier with a failing status means the backend claimed the window but applying its policy failed. Recover with `refresh()` or release it with `unregisterWindow()`.
5. Read `captureStatus(id)` before revealing content that needs a specific capture mode. A verified fallback reports `CaptureMode::MonitorOnly` and `PartiallySupported`. Exclusion reports `CaptureMode::Excluded`. Use `fallbackReason` to distinguish a compatibility fallback from a host-supplied monitor affinity.
6. Call `unregisterWindow(id)` before destroying the HWND. The demo handles this in `WM_NCDESTROY`. Register replacement windows as new identities. Call `refresh()` after relevant desktop changes such as `WM_DWMCOMPOSITIONCHANGED`.
7. Call `shutdown()` on the owning UI thread and inspect its status. Failed releases remain registered for retry. Destroy the manager after successful shutdown and after any concurrent caller or callback has finished.

Initialize the manager before accepting concurrent calls. Operations are serialized internally. Windows mutating operations with registered windows must run on the owning UI thread and return `WrongThread` otherwise. Queries and replacing the callback are callable from other threads. Keep the manager alive for the full duration of these calls.

While the SDK manages a window, keep its display-affinity setting and Core identity under the manager's control. Its baseline is defined by the state before the SDK's first successful change in a protection cycle. A host-supplied baseline can already be restrictive and will be retained when the SDK disables its own protection.

## Policy and results

| Mode | Capture behavior |
| --- | --- |
| Disabled | Restore SDK-owned affinity changes |
| Monitor | Restore SDK-owned affinity changes and allow live affinity queries |
| Standard | Apply the app's capture setting with optional per-window overrides |
| Strict | Apply the same Phase 2 capture rules as Standard |
| Custom | Use explicitly configured capture flags and per-window overrides |

An application can set `allowMonitorFallback = false` to require exclusion. `configure` updates application policy and reapplies it to registered windows. `setWindowPolicy` changes the capture override, and an empty override inherits from the application. Operations across several windows return the first failure and continue processing the other windows. Use per-window queries and events to identify the affected window. Explicitly requesting unavailable modules is surfaced when enabled. Capability queries are platform-level signals. Per-window readback is the source for the current Win32 affinity state.

Events contain an opaque ID, timestamp, severity, platform, module, error and recommended action. Callback delivery is synchronous on the caller's thread and outside internal locks. Concurrent operations can deliver concurrently or out of timestamp order. Replacing the callback does not cancel a snapshot already in dispatch. Keep callbacks short and queue slow work. Callbacks can query the manager, and thrown callback exceptions are isolated. No background polling or global hook is installed.

See [the complete Win32 example](../examples/WindowsDemo/main.cpp) for the native message loop, actual HWND adapters and two-window registration.

## Filtering automated input while allowing screenshots

```cpp
Core::Config config;
config.screenCaptureProtection = false;
config.syntheticInputProtection = true;
Core::ProtectionManager manager;
auto initialized = manager.initialize(config);
// Check initialized, register each owned HWND, then call enable and check its status.
```

The Windows backend shares low-level hooks among managers on the same UI thread. It suppresses events flagged as injected when the keyboard foreground window or the pointer target belongs to a protected registration. Wheel events pass through because their destination depends on system routing settings. It checks the registration identity before enforcing a rule. The host must run a responsive message loop on that thread. Hook processing performs no logging or subscriber calls. Windows can silently remove a hook after a timeout, so capability reporting remains partially supported. Per-window `inputStatus` reports whether filtering was installed and cumulative counts, without retaining key codes or pointer positions. Call `refresh()` on the owning UI thread to dispatch aggregated detection and blocking events after input activity.

Set `WindowPolicy::syntheticInputProtection = false` for a window where accessibility software or authorized automation must operate. This exception permits injected input from all sources for that window. Standard, Strict and Custom apply the configured filter. Disabled, Monitor and `disable()` remove the SDK's input enforcement. The demo's P shortcut changes capture policy while retaining input filtering.

The filter identifies Windows injection metadata. It cannot determine whether an event's author is a person or an AI model. Posted window messages, UI Automation patterns, direct application APIs, remote sessions and virtual hardware require separate policies and business-layer checks. Accessibility providers are still controlled by the host. Drawing the demo's text directly keeps that text out of its ordinary accessibility control values, but other applications must explicitly minimize values and actions exposed by their own providers. Screenshot access allows OCR or vision-based extraction of visible text.
