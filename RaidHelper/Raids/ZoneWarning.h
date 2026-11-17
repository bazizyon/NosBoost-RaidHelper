#pragma once
#include <string>

#include "ModContract.h"

namespace ZoneWarning {
    void Show(const ModHost* Host, TLBSWidget* Root, const std::wstring& Title, const std::wstring& Detail);
    void Hide();
    void Remove();
}
