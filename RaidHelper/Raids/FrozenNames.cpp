#include "FrozenNames.h"

#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "../Memory.h"
#include "TNTRaidPersonInfo.h"
#include "TStringList.h"

namespace {
    constexpr uintptr_t PersonInfoNames = offsetof(TNTRaidPersonInfo, names);
    constexpr uintptr_t ViewFormats = offsetof(TEWStringListViewCore, textStyles);
    constexpr uintptr_t ViewLines = offsetof(TEWStringListViewCore, stringList3);
    constexpr uintptr_t StringListItems = offsetof(TStringList, items);
    constexpr uintptr_t StringListCount = offsetof(TStringList, count);
    constexpr size_t FormatSize = 11;
    constexpr size_t FormatColor = 2;
    constexpr int MaxRows = 64;

    constexpr int FreezeCard = 569;
    constexpr ULONGLONG FreezeMs = 30000;
    constexpr ULONGLONG ScanEveryMs = 250;
    constexpr uint8_t FrozenColor[4] = {0xE6, 0x50, 0x1E, 0xFF};

    std::mutex Lock;
    std::map<long, std::string> NameOf;
    std::map<long, ULONGLONG> FrozenUntil;

    Memory::RootLookup InfoLookup("TNTRaidPersonInfo");
    ULONGLONG ScannedAt = 0;
    uintptr_t Formats = 0;
    std::vector<int> FrozenRows;
    std::map<int, uint32_t> Original;
    uintptr_t OriginalFormats = 0;

    bool WriteBytes(const uintptr_t Address, const void* Data, const size_t Size) {
        SIZE_T Written = 0;
        return WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(Address), Data, Size, &Written)
            && Written == Size;
    }

    std::vector<std::string> Split(const std::string& Text, const char By) {
        std::vector<std::string> Parts;
        std::stringstream Stream(Text);
        std::string Part;
        while (std::getline(Stream, Part, By)) Parts.push_back(Part);
        return Parts;
    }

    std::vector<std::string> RowNames(const uintptr_t View) {
        std::vector<std::string> Names;
        uintptr_t List = 0, Items = 0;
        int32_t Count = 0;
        if (!Memory::Read(View + ViewLines, List) || !Memory::Read(List + StringListItems, Items)
            || !Memory::Read(List + StringListCount, Count) || Count <= 0 || Count > MaxRows) {
            return Names;
        }
        std::vector<uintptr_t> Pairs(static_cast<size_t>(Count) * 2);
        if (!Memory::Copy(Pairs.data(), Items, Pairs.size() * sizeof(uintptr_t))) return Names;
        for (int i = 0; i < Count; ++i) {
            const uintptr_t Text = Pairs[static_cast<size_t>(i) * 2];
            int32_t Length = 0;
            std::string Name;
            if (Text && Memory::Read(Text - 4, Length) && Length > 0 && Length < 256) {
                std::string Raw(static_cast<size_t>(Length), '\0');
                if (Memory::Copy(Raw.data(), Text, Raw.size())) Name = Raw.substr(0, Raw.find('\x01'));
            }
            Names.push_back(Name);
        }
        return Names;
    }

    void RestoreAll() {
        if (OriginalFormats && OriginalFormats == Formats) {
            for (const auto& [Row, Color] : Original) {
                const uintptr_t At = Formats + static_cast<size_t>(Row) * FormatSize + FormatColor;
                uint8_t Now[4]{};
                if (Memory::Copy(Now, At, 4) && std::memcmp(Now, FrozenColor, 4) == 0) WriteBytes(At, &Color, 4);
            }
        }
        Original.clear();
        OriginalFormats = 0;
    }

    void Rescan(const TLBSWidget* Root, const ULONGLONG Now) {
        ScannedAt = Now;
        std::set<std::string> FrozenNames;
        {
            std::lock_guard Guard(Lock);
            for (auto It = FrozenUntil.begin(); It != FrozenUntil.end();) {
                if (Now >= It->second) {
                    It = FrozenUntil.erase(It);
                    continue;
                }
                const auto Name = NameOf.find(It->first);
                if (Name != NameOf.end()) FrozenNames.insert(Name->second);
                ++It;
            }
        }
        TLBSWidget* Info = InfoLookup.First(Root);
        uintptr_t View = 0, NewFormats = 0;
        std::vector<std::string> Names;
        if (Info && Memory::Read(reinterpret_cast<uintptr_t>(Info) + PersonInfoNames, View) && View
            && Memory::Read(View + ViewFormats, NewFormats) && NewFormats) {
            Names = RowNames(View);
            int32_t FormatCount = 0;
            if (!Memory::Read(NewFormats - 4, FormatCount) || FormatCount != static_cast<int32_t>(Names.size())) {
                Names.clear();
            }
        }
        if (Names.empty()) NewFormats = 0;
        std::vector<int> Rows;
        for (size_t i = 0; i < Names.size(); ++i) {
            if (!Names[i].empty() && FrozenNames.count(Names[i])) Rows.push_back(static_cast<int>(i));
        }
        if (NewFormats != Formats) {
            Original.clear();
            OriginalFormats = 0;
        } else if (Rows != FrozenRows) {
            RestoreAll();
        }
        Formats = NewFormats;
        FrozenRows = Rows;
    }

    void Paint() {
        if (!Formats || FrozenRows.empty()) return;
        const size_t Size = static_cast<size_t>(FrozenRows.back() + 1) * FormatSize;
        uint8_t Bytes[MaxRows * FormatSize];
        if (Size > sizeof(Bytes) || !Memory::Copy(Bytes, Formats, Size)) return;
        for (const int Row : FrozenRows) {
            uint8_t* Color = Bytes + static_cast<size_t>(Row) * FormatSize + FormatColor;
            if (std::memcmp(Color, FrozenColor, 4) == 0) continue;
            if (!Original.count(Row)) {
                uint32_t Saved = 0;
                std::memcpy(&Saved, Color, 4);
                Original[Row] = Saved;
                OriginalFormats = Formats;
            }
            WriteBytes(Formats + static_cast<size_t>(Row) * FormatSize + FormatColor, FrozenColor, 4);
        }
    }
}

namespace FrozenNames {
    void OnPacket(const char* Packet) {
        if (std::strncmp(Packet, "rdlst", 5) == 0) {
            std::lock_guard Guard(Lock);
            for (const std::string& Token : Split(Packet, ' ')) {
                const std::vector<std::string> Fields = Split(Token, '.');
                if (Fields.size() < 8) continue;
                const long Id = std::strtol(Fields[6].c_str(), nullptr, 10);
                if (Id > 0) NameOf[Id] = Fields[4];
            }
            return;
        }
        if (std::strncmp(Packet, "bf 1 ", 5) != 0) return;
        const std::vector<std::string> Tokens = Split(Packet, ' ');
        if (Tokens.size() < 4) return;
        const std::vector<std::string> Buff = Split(Tokens[3], '.');
        if (Buff.size() < 3 || std::atoi(Buff[1].c_str()) != FreezeCard) return;
        const long Id = std::strtol(Tokens[2].c_str(), nullptr, 10);
        const long Left = std::strtol(Buff[2].c_str(), nullptr, 10);
        std::lock_guard Guard(Lock);
        if (Left > 0) {
            FrozenUntil[Id] = GetTickCount64() + std::min<ULONGLONG>(static_cast<ULONGLONG>(Left), FreezeMs);
        } else {
            FrozenUntil.erase(Id);
        }
        ScannedAt = 0;
    }

    void Tick(const TLBSWidget* Root, const bool Enabled) {
        if (!Enabled) {
            if (!FrozenRows.empty() || !Original.empty()) {
                FrozenRows.clear();
                RestoreAll();
            }
            return;
        }
        const ULONGLONG Now = GetTickCount64();
        bool Anyone;
        {
            std::lock_guard Guard(Lock);
            Anyone = !FrozenUntil.empty();
        }
        if (!Anyone && FrozenRows.empty() && Original.empty()) return;
        if (Now - ScannedAt >= ScanEveryMs) Rescan(Root, Now);
        Paint();
    }

    std::vector<long> FrozenIds() {
        const ULONGLONG Now = GetTickCount64();
        std::vector<long> Ids;
        std::lock_guard Guard(Lock);
        for (const auto& [Id, Until] : FrozenUntil) {
            if (Now < Until) Ids.push_back(Id);
        }
        return Ids;
    }

    void Remove() {
        FrozenRows.clear();
        RestoreAll();
        Formats = 0;
        std::lock_guard Guard(Lock);
        FrozenUntil.clear();
    }
}
