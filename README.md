# Core

Core is a native C++20 SDK for protecting windows owned by the application that links it. Phase 1 provides the SDK, policy resolution, capability reporting and security events. Phase 2 provides verified Win32 display affinity for top-level application windows.

## Build and run on Windows x64

Use CMake 3.23 or newer, Ninja and a C++20 Windows x64 toolchain. For MSVC, use an x64 Developer PowerShell. For MinGW, place the x64 compiler and resource tools on PATH.

```powershell
cmake --preset windows-static
cmake --build --preset windows-static
ctest --preset windows-static -V
.\out\windows-static\CoreWindowsDemo.exe
```

Use the `windows-shared` preset to build the DLL. Launch the demo from its build directory with the matching DLL and compiler runtime available. The demo enables injected-input filtering for its two windows and allows screenshots by default. Physical clicks increase the displayed click count. Press **P** to toggle display affinity for both windows.

Windows input filtering uses the injected-event flags on low-level keyboard and mouse hooks. The SDK reports this capability as partially supported. The macOS ARM64 and x64 presets build the portable core with an unsupported platform backend. Accessibility and protected-action enforcement remain unavailable.

- [SDK integration](docs/Integration.md)
- [Architecture and file responsibilities](docs/Architecture.md)
- [Threat model and limitations](docs/ThreatModel.md)
- [Compatibility and test results](docs/Compatibility.md)
