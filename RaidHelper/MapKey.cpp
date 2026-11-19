#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>

#include "MapKey.h"

namespace MapKey {
    namespace {
        constexpr uint8_t Pattern[] = {0x56, 0x8B, 0xF0, 0x80, 0xEA, 0x01, 0x72, 0x08, 0x74, 0x22, 0xFE, 0xCA,
                                       0x74, 0x2B, 0xEB, 0x36, 0x8B, 0x86, 0x5C, 0x01, 0x00, 0x00};
        constexpr size_t Stolen = 6;

        uint8_t* Target = nullptr;
        uint8_t Saved[5]{};
        uint8_t* Trampoline = nullptr;
        bool Searched = false;

        volatile uint8_t Active = 0;
        volatile uint8_t Presses = 0;
        uint8_t Seen = 0;
        void* Continue = nullptr;

        __declspec(naked) void Stub() {
            __asm {
                test dl, dl
                jnz pass
                cmp byte ptr [Active], 0
                je pass
                inc byte ptr [Presses]
                ret
            pass:
                jmp dword ptr [Continue]
            }
        }

        uint8_t* Find() {
            const auto Base = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
            const auto* Nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(Base + reinterpret_cast<const IMAGE_DOS_HEADER*>(Base)->e_lfanew);
            const auto* Section = IMAGE_FIRST_SECTION(Nt);
            for (WORD I = 0; I < Nt->FileHeader.NumberOfSections; I++, Section++) {
                if (!(Section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
                uint8_t* Start = Base + Section->VirtualAddress;
                const size_t Size = Section->Misc.VirtualSize;
                for (size_t At = 0; At + sizeof(Pattern) <= Size; At++) {
                    if (std::memcmp(Start + At, Pattern, sizeof(Pattern)) == 0) return Start + At;
                }
            }
            return nullptr;
        }

        void WriteJump(uint8_t* From, const void* To) {
            From[0] = 0xE9;
            const int32_t Offset = static_cast<int32_t>(reinterpret_cast<uintptr_t>(To) - reinterpret_cast<uintptr_t>(From) - 5);
            std::memcpy(From + 1, &Offset, 4);
        }
    }

    bool Attach() {
        if (Target) return true;
        if (Searched) return false;
        Searched = true;
        uint8_t* Found = Find();
        if (!Found) return false;
        Trampoline = static_cast<uint8_t*>(VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!Trampoline) return false;
        std::memcpy(Trampoline, Found, Stolen);
        WriteJump(Trampoline + Stolen, Found + Stolen);
        Continue = Trampoline;
        DWORD Old = 0;
        if (!VirtualProtect(Found, 5, PAGE_EXECUTE_READWRITE, &Old)) return false;
        std::memcpy(Saved, Found, 5);
        WriteJump(Found, reinterpret_cast<const void*>(&Stub));
        VirtualProtect(Found, 5, Old, &Old);
        FlushInstructionCache(GetCurrentProcess(), Found, 5);
        Target = Found;
        return true;
    }

    void Detach() {
        if (Target) {
            DWORD Old = 0;
            if (VirtualProtect(Target, 5, PAGE_EXECUTE_READWRITE, &Old)) {
                std::memcpy(Target, Saved, 5);
                VirtualProtect(Target, 5, Old, &Old);
                FlushInstructionCache(GetCurrentProcess(), Target, 5);
            }
        }
        Target = nullptr;
        Searched = false;
        Active = 0;
        Seen = Presses;
    }

    void SetActive(const bool InRaid) {
        Active = InRaid ? 1 : 0;
    }

    bool TakePress() {
        const uint8_t Now = Presses;
        const bool Pressed = ((Now - Seen) & 1) != 0;
        Seen = Now;
        return Pressed;
    }
}
