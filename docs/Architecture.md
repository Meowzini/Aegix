# Architecture

```mermaid
flowchart TD
    App[Desktop application] --> SDK[ProtectionManager SDK]
    SDK --> Policy[Policy engine]
    SDK --> Events[Event dispatcher]
    SDK --> Capability[Capability manager]
    SDK --> Capture[Screen capture guard]
    Capability --> Backend[IPlatformBackend]
    Capture --> Backend
    Backend --> Win[Windows backend]
    Backend --> Fallback[Unsupported backend]
    Win --> OS[Win32 User32 and DWM]
```

The application supplies a native window through a platform adapter and receives an opaque SDK identifier. The manager serializes state transitions, resolves application and window policy and delegates each operation to the capture guard. The guard calls an injected backend. The same seam lets tests exercise platform-independent behavior without a desktop. The SDK snapshots the current event subscriber and calls it after releasing manager locks.

The manager owns its backend and modules through RAII. The application owns its windows. A Windows registration records an identity on the current HWND and pairs it with a fresh SDK identifier. The backend checks that identity before touching display affinity, so a recycled HWND with a different identity cannot inherit a stale registration. The SDK reads the host's affinity before making its first change, reads back the result of each attempted change, and restores the baseline on disable or detach. When a window is destroyed, its registration can be pruned during refresh or shutdown. The host should call unregister before destroying its window to complete cleanup while the native identity is live.

The Windows backend gates exclusion on DWM and a manifest-aware check for Windows 10 build 19041. When allowed, a failed exclusion attempt can use independently verified `WDA_MONITOR`. A failed transition returns the primary error. If restoration also fails, the manager emits a separate failure event and retains the baseline for retry.

## File responsibilities

| File | Responsibility |
| --- | --- |
| `CMakeLists.txt` | Static and shared SDK targets, generated export header, native manifests, demo and CTest |
| `CMakePresets.json` | Ninja presets for Windows and portable macOS builds |
| `include/Core/Core.hpp` | Protection manager lifecycle, policy, registration, status and events |
| `include/Core/Config.hpp` | Application and per-window policy configuration |
| `include/Core/Types.hpp` | Result types, protection modes and capability states |
| `include/Core/WindowHandle.hpp` | SDK identifiers and opaque adapter tokens |
| `include/Core/SecurityEvent.hpp` | Event vocabulary and callback contract |
| `include/Core/Platform/Windows.hpp` | Converts a host HWND to an SDK native token |
| `Interfaces/IPlatformBackend.hpp` | Window identity, affinity and capability operations |
| `Interfaces/IScreenCapture.hpp` | Platform-neutral affinity operations |
| `Interfaces/IPolicyEngine.hpp` | Capture policy strategy |
| `Interfaces/ISecurityEventListener.hpp` | Observer contract |
| `Interfaces/IAccessibility.hpp` | Extension contract for host-owned accessibility controls |
| `Interfaces/IInput.hpp` | Module contract for application-local input enforcement |
| `Interfaces/IAction.hpp` | Extension contract for business-layer authorization |
| `src/Core/Internal.hpp` | Private factories and event dispatcher declaration |
| `src/Core/ProtectionManager.cpp` | Lifecycle state, window registration, policy application and event construction |
| `src/Core/PolicyEngine.cpp` | Global mode and per-window capture overrides |
| `src/Core/CapabilityManager.cpp` | Native capture availability and explicit deferred-module status |
| `src/Core/EventDispatcher.cpp` | Thread-safe callback replacement, dispatch and exception isolation |
| `src/Modules/ScreenCapture.cpp` | Maps capture policy to backend exclusion or restoration |
| `src/Modules/Input.cpp` | Maps input enforcement requests to the platform backend |
| `src/Platform/Windows/WindowsBackend.cpp` | HWND validation, verified affinity and scoped injected-input hooks |
| `src/Platform/UnsupportedBackend.cpp` | Explicit capability reporting when native enforcement is unavailable |
| `examples/WindowsDemo/main.cpp` | Two windows with input filtering, click counts and optional capture protection |
| `examples/WindowsDemo/compatibility.manifest`, `compatibility.rc` | Modern OS compatibility and Per-Monitor V2 declaration |
| `tests/CoreTests.cpp` | Deterministic lifecycle, policy, cleanup recovery, events and concurrency |
| `tests/WindowsTests.cpp` | Integration coverage using real HWNDs and Win32 affinity |
| `tests/InputTests.cpp` | Real SendInput coverage for filtering, exceptions and unrelated windows |
| `tests/legacy.manifest`, `legacy.rc` | Compatibility context used to exercise the native monitor fallback |
| `docs/` | Integration, architecture, threat model and measured test outcomes |
| `LICENSE` | Distribution license status |
