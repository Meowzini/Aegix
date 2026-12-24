#pragma once

#include <Core/Types.hpp>

namespace Core {

class IActionGuard {
public:
    virtual ~IActionGuard() = default;
    [[nodiscard]] virtual Status authorize(std::uint64_t operation, std::uint64_t authorization) = 0;
};

}
