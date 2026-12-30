// Keeps space at the edges of the screen free, so that maximized windows end
// where the dock and the menu bar are.
#pragma once
#include "../core/base.h"

namespace edges {

inline std::wstring StateFile() {
    return DataFolder() + L"\\edges.state";
}

// Also for windows of a process that's gone, whose space Windows may still keep.
inline void Clean() {
    HANDLE file = CreateFileW(StateFile().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                              0, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    char text[128] = "";
    DWORD read = 0;
    ReadFile(file, text, sizeof(text) - 1, &read, nullptr);
    CloseHandle(file);
    unsigned long long a = 0, b = 0, c = 0;
    if (sscanf(text, "%llu %llu %llu", &a, &b, &c) >= 1) {
        for (unsigned long long id : {a, b, c}) {
            if (id) {
                APPBARDATA data{};
                data.cbSize = sizeof(data);
                data.hWnd = (HWND)(ULONG_PTR)id;
                SHAppBarMessage(ABM_REMOVE, &data);
            }
        }
    }
    DeleteFileW(StateFile().c_str());
}

class Space {
   public:
    // `size` in pixels, 0 to give the space back.
    void Set(HWND owner, UINT edge, const RECT& screen, int size) {
        if (size <= 0) {
            Remove();
            return;
        }
        APPBARDATA data{};
        data.cbSize = sizeof(data);
        data.hWnd = owner;
        if (!m_owner) {
            data.uCallbackMessage = WM_APP + 20;
            // It says no to someone it already knows, like after its taskbar came later than us.
            if (!SHAppBarMessage(ABM_NEW, &data) && (SHAppBarMessage(ABM_REMOVE, &data), !SHAppBarMessage(ABM_NEW, &data))) {
                Log(L"Windows gave no space at an edge");
                return;
            }
            m_owner = owner;
            m_rect = {};
        }
        data.uEdge = edge;
        data.rc = screen;
        auto fit = [&] {
            RECT& r = data.rc;
            edge == ABE_TOP ? r.bottom = r.top + size : edge == ABE_BOTTOM ? r.top = r.bottom - size : edge == ABE_LEFT ? r.right = r.left + size : r.left = r.right - size;
        };
        fit();
        SHAppBarMessage(ABM_QUERYPOS, &data);
        fit();  // The other edge moves along with the one that was corrected.
        if (!EqualRect(&data.rc, &m_rect)) {
            SHAppBarMessage(ABM_SETPOS, &data);
            m_rect = data.rc;
        }
    }
    const RECT& Where() const { return m_rect; }
    void Forget() { m_owner = nullptr; }  // Explorer was restarted.
    void Remove() {
        if (m_owner) {
            APPBARDATA data{};
            data.cbSize = sizeof(data);
            data.hWnd = m_owner;
            SHAppBarMessage(ABM_REMOVE, &data);
            m_owner = nullptr;
            m_rect = {};
        }
    }

   private:
    HWND m_owner = nullptr;
    RECT m_rect{};
};

inline void Remember(HWND a, HWND b, HWND c) {
    char text[96];
    snprintf(text, sizeof(text), "%llu %llu %llu", (unsigned long long)(ULONG_PTR)a, (unsigned long long)(ULONG_PTR)b, (unsigned long long)(ULONG_PTR)c);
    WriteFileText(StateFile(), text, false);
}

}  // namespace edges
