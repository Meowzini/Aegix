#include "Internal.hpp"

namespace Core {

void EventDispatcher::set(EventCallback callback)
{
    std::shared_ptr<const EventCallback> replacement;
    if (callback)
        replacement = std::make_shared<const EventCallback>(std::move(callback));
    {
        const std::lock_guard lock(mutex_);
        replacement.swap(callback_);
    }
}

void EventDispatcher::publish(const std::vector<SecurityEvent>& events) const noexcept
{
    if (events.empty())
        return;
    std::shared_ptr<const EventCallback> callback;
    {
        const std::lock_guard lock(mutex_);
        callback = callback_;
    }
    if (!callback)
        return;
    for (const auto& event : events) {
        try {
            (*callback)(event);
        } catch (...) {
        }
    }
}

}
