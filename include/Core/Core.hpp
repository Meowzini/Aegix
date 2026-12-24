#pragma once

#include <Core/Config.hpp>
#include <Core/Interfaces/IPlatformBackend.hpp>
#include <Core/Interfaces/IPolicyEngine.hpp>
#include <Core/Interfaces/ISecurityEventListener.hpp>
#include <vector>

namespace Core {

class CORE_EXPORT ProtectionManager {
public:
    ProtectionManager();
    explicit ProtectionManager(std::unique_ptr<IPlatformBackend> backend,
                               std::unique_ptr<IPolicyEngine> policy = {});
    ~ProtectionManager() noexcept;

    ProtectionManager(const ProtectionManager&) = delete;
    ProtectionManager& operator=(const ProtectionManager&) = delete;

    [[nodiscard]] Status initialize(Config config = {});
    [[nodiscard]] Status configure(Config config);
    [[nodiscard]] Status enable();
    [[nodiscard]] Status disable();
    [[nodiscard]] Status refresh();
    [[nodiscard]] Status shutdown();

    [[nodiscard]] Registration registerWindow(NativeWindow native, WindowPolicy policy = {});
    [[nodiscard]] Status unregisterWindow(WindowHandle window);
    [[nodiscard]] Status setWindowPolicy(WindowHandle window, WindowPolicy policy);

    [[nodiscard]] CaptureStatus captureStatus(WindowHandle window) const;
    [[nodiscard]] InputStatus inputStatus(WindowHandle window) const;
    [[nodiscard]] std::vector<Capability> capabilities() const;

    void setEventCallback(EventCallback callback);
    void setEventListener(std::shared_ptr<ISecurityEventListener> listener);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
