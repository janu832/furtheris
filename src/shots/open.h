// How the shell opens it.
#pragma once
#include "../shell/taskbar.h"

namespace shots {

// "bar", "record", "screen" or "part".
inline void Open(PCWSTR what) { taskbar::Start(std::wstring(L"--capture ") + what + (g_studio ? L" --studio" : L"")); }

}  // namespace shots
