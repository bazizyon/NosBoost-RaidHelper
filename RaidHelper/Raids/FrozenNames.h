#pragma once
#include <vector>

struct TLBSWidget;

namespace FrozenNames {
    void OnPacket(const char* Packet);
    void Tick(const TLBSWidget* Root, bool Enabled);
    void Remove();
    std::vector<long> FrozenIds();
}
