#pragma once

#include <Core/SecurityEvent.hpp>

namespace Core {

class ISecurityEventListener {
public:
    virtual ~ISecurityEventListener() = default;
    virtual void onSecurityEvent(const SecurityEvent& event) = 0;
};

}
