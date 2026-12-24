# Threat model

## Assets and trust boundaries

Core Phase 2 covers rendered pixels in application-owned top-level HWNDs. Examples include credentials, financial data and confidential records displayed by the host. The application controls when that data is rendered and whether to require verified exclusion before it is shown. A host can hide or replace sensitive content if exclusion cannot be verified.

The SDK relies on the operating system and the desktop compositor to enforce display affinity on capture paths that honor it. A successful Win32 readback proves the configured affinity for that HWND. The compatibility matrix records the capture behaviors checked separately. Process ownership checks prevent the SDK from applying affinity to other applications. Core operates under the host process's normal user privileges.

## Threats and limits

| Threat or failure | Phase 2 behavior |
| --- | --- |
| Screenshot, screen share or recording path that honors Win32 affinity | Request exclusion and confirm readback. Optional monitor fallback requests blanked content on compatible paths. |
| Camera, capture hardware, privileged OS components or a capture path that ignores affinity | Pixels can remain observable. Keep sensitive content out of the rendered view when these paths are in scope. |
| Injected or compromised code in the host process | In-process code can read state or change how content is rendered. The SDK assumes the host is trusted. |
| Flagged injected keyboard or mouse input | Optional input filtering suppresses events targeting protected registrations. Windows reports these flags for supported injection paths. Physical input and unflagged events pass through. |
| Accessibility clients, clipboard access, posted window messages or direct business API calls | These channels require application-specific accessibility and business-layer enforcement. |
| Grab before affinity is applied, cache from a prior frame, or capture during a policy change | Register before displaying protected material and make rendering conditional on the required verified affinity. Affinity cannot recall prior copies. |
| Window destruction, HWND reuse, compositor or desktop change | Register replacements, verify live state, refresh after desktop changes and handle native errors. Desktop environment changes may invalidate earlier observations. |
| Agent identifying protected content via process names, window metadata or inference | Display affinity applies to window capture. Treat names, titles and application status as ordinary exposed metadata. |

Windows display affinity is a limited OS feature whose effectiveness depends on the capture path. [Microsoft display affinity guidance](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowdisplayaffinity)

Apple describes `NSWindowSharingNone` as legacy and advises against using it to omit content from capture. A future AppKit integration can replace sensitive content with placeholders in the application's own rendering when required, with explicit availability reporting. [Apple window-sharing documentation](https://developer.apple.com/documentation/appkit/nswindow/sharingtype-swift.enum/none) · [ScreenCaptureKit documentation](https://developer.apple.com/documentation/ScreenCaptureKit)

Input filtering applies to software using flagged injection paths, including some assistive technologies. Configure appropriate per-window exceptions. Hardware-correlated or unflagged events cannot establish human intent, and a screenshot that is available to a person can also supply visible content to an agent. The SDK offers no general agent-identity detector. [Keyboard injection flags](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-kbdllhookstruct) · [Low-level hook delivery and timeout behavior](https://learn.microsoft.com/en-us/windows/win32/winmsg/lowlevelkeyboardproc)
