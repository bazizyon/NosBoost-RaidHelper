#pragma once
#include <string>
#include <vector>

#include "ModContract.h"

namespace Raids {
    struct Option {
        const wchar_t* Label;
        const wchar_t* IniKey;
        bool* Value;
        std::vector<std::wstring> Help;
    };

    struct Module {
        const wchar_t* Name;
        std::vector<Option> Options;
        void (*OnPacket)(const char* Packet);
        void (*Tick)(const ModHost* Host, TLBSWidget* Root, const TickContext& Context);
        void (*Remove)();
    };

    bool HideGlacerusChatter();
    bool SwallowGuri(int Type, const std::vector<std::string>& Fields);

    const std::vector<Module*>& All();
    void OnRawPacket(const char* Packet, bool IsSend);
    void Tick(const ModHost* Host, TLBSWidget* Root, const TickContext& Context);
    void Remove();
}
