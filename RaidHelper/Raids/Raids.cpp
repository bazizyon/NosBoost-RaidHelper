#include "RaidModule.h"

#include "ZoneWarning.h"

namespace Raids {
    Module* GlacerusModule();
    Module* KertosModule();
    std::vector<Module*> MechanicModules();

    const std::vector<Module*>& All() {
        static const std::vector<Module*> List = [] {
            std::vector<Module*> Made = {GlacerusModule(), KertosModule()};
            for (Module* Entry : MechanicModules()) Made.push_back(Entry);
            return Made;
        }();
        return List;
    }

    void OnRawPacket(const char* Packet, const bool IsSend) {
        if (IsSend || !Packet) return;
        for (Module* Raid : All()) {
            if (Raid->OnPacket) Raid->OnPacket(Packet);
        }
    }

    void Tick(const ModHost* Host, TLBSWidget* Root, const TickContext& Context) {
        for (Module* Raid : All()) {
            if (Raid->Tick) Raid->Tick(Host, Root, Context);
        }
    }

    void Remove() {
        for (Module* Raid : All()) {
            if (Raid->Remove) Raid->Remove();
        }
        ZoneWarning::Remove();
    }
}
