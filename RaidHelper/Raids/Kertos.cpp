#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "RaidModule.h"
#include "Mechanics.h"

namespace {
    constexpr int KertosRaid = 13;
    constexpr int BossVnum = 1046;
    constexpr int DropTargetGuri = 11;

    bool KeepTarget = true;
    std::atomic<bool> InKertos{false};
    std::atomic<long> BossId{0};

    void OnPacket(const char* Packet) {
        if (std::strncmp(Packet, "rdlst", 5) == 0) {
            int Raid = 0;
            if (std::sscanf(Packet, "%*s %*d %*d %d", &Raid) == 1) InKertos = Raid == KertosRaid;
        } else if (std::strncmp(Packet, "c_map ", 6) == 0) {
            const size_t Length = std::strlen(Packet);
            if (Length && Packet[Length - 1] == '1') {
                InKertos = false;
                BossId = 0;
            }
        } else if (std::strncmp(Packet, "in 3 ", 5) == 0) {
            int Vnum = 0;
            long Id = 0;
            if (std::sscanf(Packet, "in 3 %d %ld", &Vnum, &Id) == 2 && Vnum == BossVnum) BossId = Id;
        }
    }

    Raids::Module Kertos{
        L"Kertos",
        {
            {L"Keep the boss targeted", L"KertosKeepTarget", &KeepTarget, {
                L"Keep the boss targeted",
                L"When Kertos howls, the game drops your target and",
                L"you have to click him again. With this on, he stays",
                L"targeted through the howl.",
            }},
            {L"Warnings", L"KertosWarnings", &Mechanics::KertosWarnings, {
                L"Warnings",
                L"Countdown before Storm of Rage, the hit that",
                L"follows his howl.",
            }},
        },
        &OnPacket,
        nullptr,
        nullptr,
    };
}

namespace Raids {
    bool SwallowGuri(const int Type, const std::vector<std::string>& Fields) {
        if (Type != DropTargetGuri || !KeepTarget || !InKertos || Fields.size() < 2 || Fields[0] != "3") return false;
        const long Id = std::strtol(Fields[1].c_str(), nullptr, 10);
        return Id != 0 && Id == BossId;
    }

    Module* KertosModule() {
        return &Kertos;
    }
}
