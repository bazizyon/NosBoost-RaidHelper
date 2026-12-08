#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>

#include "BossGauge.h"

namespace BossGauge {
    namespace {
        struct Site {
            uint8_t* At;
            uint8_t Game;
            uint8_t Steady;
        };

        struct Patch {
            std::vector<int> Bytes;
            std::vector<size_t> Offsets;
            std::vector<uint8_t> Steady;
        };

        const std::vector<Patch> Patches = {
            {{0xC7, 0x83, 0xA4, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00,
              0xC7, 0x83, 0xA8, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00}, {6}, {0}},
            {{0x66, 0x8B, 0x93, -1, 0x01, 0x00, 0x00, 0x66, 0x83, 0xEA, 0x05, 0x8B, 0x83, -1, 0x00, 0x00, 0x00,
              0xE8, -1, -1, -1, -1, 0xC6, 0x83, -1, 0x00, 0x00, 0x00, 0x01}, {10, 28}, {0, 0}},
            {{0x80, 0x7D, 0x08, 0x00, 0x0F, 0x84, -1, -1, -1, -1, 0x8B, 0x45, 0xF8, 0x3B, 0x43, 0x30, 0x0F, 0x8D},
             {4, 5}, {0x90, 0xE9}},
        };

        std::vector<Site> Sites;
        bool Searched = false;
        bool Applied = false;

        bool Matches(const uint8_t* At, const std::vector<int>& Bytes) {
            for (size_t i = 0; i < Bytes.size(); i++) {
                if (Bytes[i] >= 0 && At[i] != static_cast<uint8_t>(Bytes[i])) return false;
            }
            return true;
        }

        void FindSites() {
            Searched = true;
            const auto Base = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
            const auto* Nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(Base + reinterpret_cast<const IMAGE_DOS_HEADER*>(Base)->e_lfanew);
            const auto* Section = IMAGE_FIRST_SECTION(Nt);
            for (WORD I = 0; I < Nt->FileHeader.NumberOfSections; I++, Section++) {
                if (!(Section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
                uint8_t* Start = Base + Section->VirtualAddress;
                const size_t Size = Section->Misc.VirtualSize;
                for (const Patch& Entry : Patches) {
                    for (size_t At = 0; At + Entry.Bytes.size() <= Size; At++) {
                        if (!Matches(Start + At, Entry.Bytes)) continue;
                        for (size_t k = 0; k < Entry.Offsets.size(); k++) {
                            uint8_t* Byte = Start + At + Entry.Offsets[k];
                            Sites.push_back({Byte, *Byte, Entry.Steady[k]});
                        }
                    }
                }
            }
        }

        void WriteAll(const bool Steady) {
            for (size_t i = 0; i < Sites.size();) {
                size_t Count = 1;
                while (i + Count < Sites.size() && Sites[i + Count].At == Sites[i].At + Count && Count < 2) Count++;
                uint8_t Bytes[2];
                for (size_t k = 0; k < Count; k++) Bytes[k] = Steady ? Sites[i + k].Steady : Sites[i + k].Game;
                uint8_t* At = Sites[i].At;
                DWORD Old = 0;
                if (VirtualProtect(At, Count, PAGE_EXECUTE_READWRITE, &Old)) {
                    if (Count == 2) {
                        uint16_t Word;
                        std::memcpy(&Word, Bytes, 2);
                        *reinterpret_cast<volatile uint16_t*>(At) = Word;
                    } else {
                        *At = Bytes[0];
                    }
                    VirtualProtect(At, Count, Old, &Old);
                    FlushInstructionCache(GetCurrentProcess(), At, Count);
                }
                i += Count;
            }
        }
    }

    void SetSteady(const bool Steady) {
        if (Steady == Applied) return;
        if (!Searched) FindSites();
        WriteAll(Steady);
        Applied = Steady;
    }

    void Restore() {
        SetSteady(false);
    }
}
