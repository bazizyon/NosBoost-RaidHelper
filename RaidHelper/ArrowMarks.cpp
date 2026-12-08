#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>

#include "ArrowMarks.h"

namespace ArrowMarks {
    namespace {
        constexpr uint8_t TickEnd[] = {0x89, 0x43, 0x48, 0x8B, 0xD5, 0x8B, 0xC3, 0xE8, 0, 0, 0, 0, 0x5D, 0x5F, 0x5E, 0x5B, 0xC3};
        constexpr size_t TickCallAt = 7;
        constexpr uint8_t ColorPick[] = {0x80, 0x7B, 0x30, 0x00, 0x74, 0x19, 0x68, 0x00, 0x00, 0xFF, 0xFF, 0x6A, 0x3C};
        constexpr size_t ColorStolen = 6;
        constexpr size_t RedAt = 6;
        constexpr size_t AfterPushes = 13;
        constexpr size_t WhiteAt = 6 + 0x19;

        constexpr size_t ObjectSize = 0x54;
        constexpr size_t TemplateSize = 0x44;
        constexpr size_t VmtBefore = 0x4C;
        constexpr size_t VmtAfter = 0x40;
        constexpr size_t MaxArrows = 16;
        constexpr float HeadFactor = 1.67f;

        uint8_t* CallSite = nullptr;
        uint8_t SavedCall[5]{};
        uint8_t* ColorSite = nullptr;
        uint8_t SavedColor[ColorStolen]{};
        bool Searched = false;

        void* DrawFn = nullptr;
        void* RedPush = nullptr;
        void* WhitePush = nullptr;
        void* AfterColor = nullptr;
        uintptr_t OurVmt = 0;
        volatile uint32_t Color = 0xFF00FF00;
        volatile uintptr_t RealMarker = 0;
        volatile uint32_t Count = 0;
        uintptr_t Objects[MaxArrows]{};

        alignas(16) uint8_t VmtCopy[VmtBefore + VmtAfter]{};
        alignas(16) uint8_t Storage[MaxArrows][ObjectSize]{};

        __declspec(naked) void DrawStub() {
            __asm {
                mov dword ptr [RealMarker], eax
                push ebx
                push esi
                push edi
                mov edi, edx
                call dword ptr [DrawFn]
                xor esi, esi
            next:
                cmp esi, dword ptr [Count]
                jae done
                lea ebx, [Objects]
                mov eax, dword ptr [ebx + esi * 4]
                mov edx, edi
                call dword ptr [DrawFn]
                inc esi
                jmp next
            done:
                pop edi
                pop esi
                pop ebx
                ret
            }
        }

        __declspec(naked) void ColorStub() {
            __asm {
                mov eax, dword ptr [ebx]
                cmp eax, dword ptr [OurVmt]
                jne game
                push dword ptr [Color]
                push 0x3C
                jmp dword ptr [AfterColor]
            game:
                cmp byte ptr [ebx + 0x30], 0
                je white
                jmp dword ptr [RedPush]
            white:
                jmp dword ptr [WhitePush]
            }
        }

        uint8_t* Find(const uint8_t* Pattern, const size_t Size, const size_t SkipFrom, const size_t SkipTo) {
            const auto Base = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
            const auto* Nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(Base + reinterpret_cast<const IMAGE_DOS_HEADER*>(Base)->e_lfanew);
            const auto* Section = IMAGE_FIRST_SECTION(Nt);
            for (WORD I = 0; I < Nt->FileHeader.NumberOfSections; I++, Section++) {
                if (!(Section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
                uint8_t* Start = Base + Section->VirtualAddress;
                const size_t Length = Section->Misc.VirtualSize;
                for (size_t At = 0; At + Size <= Length; At++) {
                    bool Match = true;
                    for (size_t K = 0; K < Size && Match; K++) {
                        if (K >= SkipFrom && K < SkipTo) continue;
                        Match = Start[At + K] == Pattern[K];
                    }
                    if (Match) return Start + At;
                }
            }
            return nullptr;
        }

        void WriteRel(uint8_t* From, const uint8_t Opcode, const void* To) {
            From[0] = Opcode;
            const int32_t Offset = static_cast<int32_t>(reinterpret_cast<uintptr_t>(To) - reinterpret_cast<uintptr_t>(From) - 5);
            std::memcpy(From + 1, &Offset, 4);
        }

        bool Patch(uint8_t* At, const void* Bytes, const size_t Size) {
            DWORD Old = 0;
            if (!VirtualProtect(At, Size, PAGE_EXECUTE_READWRITE, &Old)) return false;
            std::memcpy(At, Bytes, Size);
            VirtualProtect(At, Size, Old, &Old);
            FlushInstructionCache(GetCurrentProcess(), At, Size);
            return true;
        }

        bool ReadOk(const uintptr_t Address, void* Out, const size_t Size) {
            SIZE_T Got = 0;
            return Address >= 0x10000
                && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(Address), Out, Size, &Got) && Got == Size;
        }
    }

    bool Attach() {
        if (CallSite) return true;
        if (Searched) return false;
        Searched = true;
        uint8_t* Tick = Find(TickEnd, sizeof(TickEnd), TickCallAt + 1, TickCallAt + 5);
        uint8_t* Pick = Find(ColorPick, sizeof(ColorPick), 0, 0);
        if (!Tick || !Pick) return false;
        uint8_t* Call = Tick + TickCallAt;
        int32_t Rel = 0;
        std::memcpy(&Rel, Call + 1, 4);
        DrawFn = Call + 5 + Rel;
        RedPush = Pick + RedAt;
        WhitePush = Pick + WhiteAt;
        AfterColor = Pick + AfterPushes;

        std::memcpy(SavedColor, Pick, ColorStolen);
        uint8_t Jump[ColorStolen];
        WriteRel(Jump, 0xE9, reinterpret_cast<const void*>(&ColorStub));
        Jump[5] = 0x90;
        if (!Patch(Pick, Jump, ColorStolen)) return false;
        ColorSite = Pick;

        std::memcpy(SavedCall, Call, 5);
        uint8_t NewCall[5];
        WriteRel(NewCall, 0xE8, reinterpret_cast<const void*>(&DrawStub));
        if (!Patch(Call, NewCall, 5)) {
            Detach();
            return false;
        }
        CallSite = Call;
        return true;
    }

    void Detach() {
        Count = 0;
        if (CallSite) Patch(CallSite, SavedCall, 5);
        if (ColorSite) Patch(ColorSite, SavedColor, ColorStolen);
        CallSite = nullptr;
        ColorSite = nullptr;
        Searched = false;
        OurVmt = 0;
    }

    void Set(const std::vector<uintptr_t>& Entities, const uint32_t Argb) {
        if (!CallSite || Entities.empty() || !RealMarker) {
            Count = 0;
            return;
        }
        if (!OurVmt) {
            uintptr_t Vmt = 0;
            if (!ReadOk(RealMarker, &Vmt, 4) || !ReadOk(Vmt - VmtBefore, VmtCopy, sizeof(VmtCopy))) {
                Count = 0;
                return;
            }
            OurVmt = reinterpret_cast<uintptr_t>(VmtCopy) + VmtBefore;
        }
        uint8_t Template[TemplateSize];
        if (!ReadOk(RealMarker, Template, TemplateSize)) {
            Count = 0;
            return;
        }
        Color = Argb;
        uint32_t Made = 0;
        for (const uintptr_t Entity : Entities) {
            if (Made >= MaxArrows) break;
            if (!Entity) continue;
            uint8_t* Object = Storage[Made];
            std::memcpy(Object, Template, TemplateSize);
            std::memcpy(Object, &OurVmt, 4);
            std::memcpy(Object + 0x34, &Entity, 4);
            Object[0x38] = 1;
            std::memcpy(Object + 0x3C, &HeadFactor, 4);
            Objects[Made] = reinterpret_cast<uintptr_t>(Object);
            Made++;
        }
        Count = Made;
    }
}
