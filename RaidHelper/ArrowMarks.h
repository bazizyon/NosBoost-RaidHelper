#pragma once
#include <cstdint>
#include <vector>

namespace ArrowMarks {
    bool Attach();
    void Detach();
    void Set(const std::vector<uintptr_t>& Entities, uint32_t Argb);
}
