# Compatibility and test results

Verified locally on Windows x64 build **26300**, using MinGW-w64 GCC **16.2.0**, CMake **4.4.5** and Ninja on an interactive desktop with DWM composition. Static and DLL builds each passed **6 of 6** CTest cases after input filtering was added.

| Scenario | Observed result |
| --- | --- |
| Windows static build and native demo link | Passed |
| Windows DLL build and native demo link | Passed |
| Core policy, lifecycle, failed-cleanup retry, observers and concurrent initialization | Passed in both builds |
| Windows display affinity with the modern host manifest | `GetWindowDisplayAffinity` read back `0x11` in both builds |
| Windows fallback with a legacy host manifest on the same OS | `GetWindowDisplayAffinity` read back `0x01`. Disabling fallback surfaced an unsupported status and restored the SDK-owned changes. |
| GDI desktop capture with `BitBlt` and `CAPTUREBLT` | In both builds, the test marker was visible before protection, absent from the sampled desktop pixel with `0x11` and `0x01`, and visible again after restoration |
| Multiple simultaneous top-level windows and HWND recreation | Passed in both builds |
| Child HWND, system desktop HWND, competing manager and off-UI-thread mutation | Rejected as expected in both builds |
| Restoration of host-supplied `WDA_MONITOR` | Passed in both builds |
| Unsupported capture policy | Passed with a fake backend and with the real Win32 fallback fixture |
| Windows Snipping Tool and Print Screen | Untested |
| OBS Studio and Windows Graphics Capture | Untested |
| Legacy Windows operating systems and MSVC | Untested. The fallback fixture changes the application manifest on the tested Windows host. |
| Permission failures, RDP sessions, multiple monitors and high-DPI transitions | Untested |
| macOS ARM64, macOS x64 and ScreenCaptureKit | Untested. The Phase 1 backend reports capture enforcement as unsupported. |
| UI Automation, macOS accessibility clients and assistive software | Deferred |
| Flagged SendInput keyboard and mouse events | Blocked in the protected window in both static and DLL builds. The same events reached an unregistered test window. |
| Per-window input exception, Monitor and disable | Injected input passed with the exception enabled, in Monitor mode and after disable. Filtering resumed after removing the exception. |
| Capture independence | Win32 read back `WDA_NONE` while input filtering was enabled. |
| Sky click attempt against the updated demo | The displayed received-click count remained zero after a Sky click. A subsequent capture showed the demo content with capture protection disabled. |
| Physical input, input latency and action authorization | Untested |

The GDI test samples a single pixel from a generated marker window and stores no screenshot. It skips if the marker cannot be observed before changing affinity, such as on an unavailable desktop. The pixel result applies to this capture path and this test setup.

The input integration test needs an idle interactive desktop and focus on its own windows. It skips when it cannot acquire initial focus and writes its outcome to `input-test-result.txt` in the test executable's build directory. Early runs without foreground access were skipped. Cursor movement or overlapping windows can interfere with mouse assertions. The recorded successful runs exercised both filtering and permitted input delivery.
