#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>

#include "PickupRange.h"

namespace PickupRange {
    namespace {
        constexpr uint8_t Pattern[] = {0x55, 0x8B, 0xEC, 0x8B, 0xD0, 0x83, 0x7A, 0x08, 0xFF, 0x73, 0x0E,
                                       0xD9, 0x45, 0x08, 0xD8, 0x1D};

        float* Range = nullptr;
        float Original = 0.0f;
        bool Searched = false;
        bool Changed = false;

        float* Find() {
            const auto Base = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
            const auto* Nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(Base + reinterpret_cast<const IMAGE_DOS_HEADER*>(Base)->e_lfanew);
            const auto* Section = IMAGE_FIRST_SECTION(Nt);
            const uintptr_t ImageEnd = reinterpret_cast<uintptr_t>(Base) + Nt->OptionalHeader.SizeOfImage;
            for (WORD I = 0; I < Nt->FileHeader.NumberOfSections; I++, Section++) {
                if (!(Section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
                uint8_t* Start = Base + Section->VirtualAddress;
                const size_t Size = Section->Misc.VirtualSize;
                for (size_t At = 0; At + sizeof(Pattern) + 4 <= Size; At++) {
                    if (std::memcmp(Start + At, Pattern, sizeof(Pattern)) != 0) continue;
                    uintptr_t Address = 0;
                    std::memcpy(&Address, Start + At + sizeof(Pattern), 4);
                    if (Address < reinterpret_cast<uintptr_t>(Base) || Address + 4 > ImageEnd) return nullptr;
                    return reinterpret_cast<float*>(Address);
                }
            }
            return nullptr;
        }

        void Write(const float Value) {
            DWORD Old = 0;
            if (!VirtualProtect(Range, 4, PAGE_READWRITE, &Old)) return;
            *Range = Value;
            VirtualProtect(Range, 4, Old, &Old);
        }
    }

    void Set(const float Value) {
        if (!Range) {
            if (Searched) return;
            Searched = true;
            Range = Find();
            if (!Range) return;
            Original = *Range;
        }
        const float Want = Value > 0.0f ? Value : Original;
        if (*Range == Want) return;
        Write(Want);
        Changed = Want != Original;
    }

    void Restore() {
        if (Range && Changed) Write(Original);
        Changed = false;
    }
}
