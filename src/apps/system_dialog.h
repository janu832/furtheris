// The window in which an app of any kind lets one choose a file or a folder.
// Windows makes it, inside of that app. It's read and filled in from here with
// the same messages that a mouse and a keyboard would cause, while ours is
// shown instead of it.
#pragma once
#include "../core/base.h"

namespace dialogs {

inline constexpr PCWSTR kHidden = L"FurtherisDialogHidden", kPicker = L"FurtherisPicker", kLeave = L"FurtherisDialogLeave";

inline std::wstring ClassOf(HWND window) {
    WCHAR name[64] = L"";
    GetClassNameW(window, name, ARRAYSIZE(name));
    return name;
}

inline LRESULT Ask(HWND window, UINT message, WPARAM wParam = 0, LPARAM lParam = 0, LRESULT otherwise = 0) {
    DWORD_PTR result = 0;
    return SendMessageTimeoutW(window, message, wParam, lParam, SMTO_ABORTIFHUNG, 1500, &result) ? (LRESULT)result : otherwise;
}
inline std::wstring TextOf(HWND window) {
    const LRESULT length = std::clamp<LRESULT>(Ask(window, WM_GETTEXTLENGTH), 0, 32000);
    std::wstring text(length + 1, L'\0');
    text.resize(std::clamp<LRESULT>(Ask(window, WM_GETTEXT, text.size(), (LPARAM)text.data()), 0, length));
    return text;
}

// Out of sight, but it stays where it is and keeps working.
inline void Hide(HWND window) {
    SetWindowLongPtrW(window, GWL_EXSTYLE, GetWindowLongPtrW(window, GWL_EXSTYLE) | WS_EX_LAYERED);
    SetLayeredWindowAttributes(window, 0, 0, LWA_ALPHA);
    SetPropW(window, kHidden, (HANDLE)1);
}
inline void Unhide(HWND window) {
    if (RemovePropW(window, kHidden)) {
        SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA);
        SetWindowLongPtrW(window, GWL_EXSTYLE, GetWindowLongPtrW(window, GWL_EXSTYLE) & ~WS_EX_LAYERED);
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
    }
}
// After Furtheris is gone, however that happened.
inline void UnhideAll() {
    EnumWindows([](HWND window, LPARAM) {
        if (GetPropW(window, kHidden)) {
            Unhide(window);
        }
        return TRUE;
    }, 0);
}

// The window of the app that waits for a dialog: the first one of those that own it
// which `is` takes, or the dialog itself.
template <class Is>
HWND AskedBy(HWND dialog, Is is) {
    for (HWND w = dialog; w; w = GetWindow(w, GW_OWNER)) {
        if (is(w)) {
            return w;
        }
    }
    return dialog;
}
// Whether the app was minimized, and its dialog with it. It still waits.
inline bool IsAway(HWND dialog) {
    return IsIconic(dialog) || (!IsWindowVisible(dialog) && IsIconic(AskedBy(dialog, [](HWND w) { return IsIconic(w) != FALSE; })));
}

struct Choice {
    HWND box = nullptr;
    std::vector<std::wstring> items;
    int chosen = 0;
};

// "Obrazy (*.jpg;*.png)" -> "*.jpg", "*.png". Empty for everything.
inline std::vector<std::wstring> PatternsOf(const std::wstring& text) {
    std::vector<std::wstring> all;
    for (size_t at = 0; (at = text.find(L"*.", at)) != std::wstring::npos;) {
        const size_t end = std::min(text.find_first_of(L";,) ", at), text.size());
        std::wstring one = text.substr(at, end - at);
        CharLowerBuffW(one.data(), (DWORD)one.size());
        if (one == L"*.*" || one == L"*.") {
            return {};
        }
        all.push_back(one);
        at = end;
    }
    return all;
}

class SystemDialog {
   public:
    enum Mode { None, Open, Save, Folder };
    Mode mode = None;
    HWND window = nullptr;
    std::wstring title, name, button, address;
    std::vector<Choice> choices;  // The first one is the type of files, if there are types.
    bool strange = false;         // Has something in it that ours doesn't have.

    static bool MayBe(HWND window) { return ClassOf(window) == L"#32770" && FindWindowExW(window, nullptr, L"DUIViewWndClassName", nullptr); }

    bool Read(HWND dialog) {
        *this = {};
        window = dialog;
        m_ok = GetDlgItem(dialog, IDOK);
        if (!m_ok || !GetDlgItem(dialog, IDCANCEL)) {
            return false;
        }
        std::vector<HWND> all;
        EnumChildWindows(dialog, [](HWND child, LPARAM list) {
            ((std::vector<HWND>*)list)->push_back(child);
            return TRUE;
        }, (LPARAM)&all);
        for (HWND w : all) {
            if (ClassOf(w) != L"Edit" || InAddress(w)) {
                continue;
            }
            const int id = GetDlgCtrlID(w);
            const Mode kind = id == 1152 ? Folder : id == 1001 ? Save : Under(w, 1148) ? Open : None;
            if (kind != None && IsWindowVisible(w)) {
                mode = kind;
                m_name = w;
            }
        }
        if (mode == None) {
            return false;
        }
        for (HWND w : all) {
            const std::wstring type = ClassOf(w);
            if (!IsWindowVisible(w) || InAddress(w)) {
                continue;
            }
            if (type == L"ComboBox" && !IsChild(w, m_name) && w != m_name) {
                Choice choice;
                choice.box = w;
                const LRESULT count = std::clamp<LRESULT>(Ask(w, CB_GETCOUNT), 0, 300);
                for (LRESULT i = 0; i < count; i++) {
                    std::wstring text(std::clamp<LRESULT>(Ask(w, CB_GETLBTEXTLEN, i), 0, 4000) + 1, L'\0');
                    text.resize(std::clamp<LRESULT>(Ask(w, CB_GETLBTEXT, i, (LPARAM)text.data()), 0, (LRESULT)text.size() - 1));
                    choice.items.push_back(text);
                }
                choice.chosen = (int)Ask(w, CB_GETCURSEL);
                const bool types = std::any_of(choice.items.begin(), choice.items.end(), [](auto& s) { return s.find(L"*.") != std::wstring::npos; });
                if (!choice.items.empty()) {
                    choices.insert(types ? choices.begin() : choices.end(), std::move(choice));
                }
            } else if (type == L"Button" && w != m_ok) {
                const int id = GetDlgCtrlID(w);
                strange |= id != IDCANCEL && id != 1038 && id != 9 && !TextOf(w).empty();
            } else if (type == L"Edit" && w != m_name) {
                strange = true;
            } else if (type == L"ToolbarWindow32" && ClassOf(GetParent(w)) == L"Breadcrumb Parent") {
                address = TextOf(w);
            }
        }
        for (HWND w : all) {
            if (address.empty() && ClassOf(w) == L"ToolbarWindow32" && ClassOf(GetParent(w)) == L"Breadcrumb Parent") {
                address = TextOf(w);
            }
        }
        title = TextOf(dialog);
        name = TextOf(m_name);
        button = TextOf(m_ok);
        std::erase(button, L'&');
        return true;
    }

    // For the log, when something doesn't fit.
    std::wstring Describe() const {
        std::wstring text = Format(L"mode %d, %zu choices, strange %d, address \"%s\", name \"%s\"", mode, choices.size(), strange, address.c_str(), name.c_str());
        return text;
    }

    // The folder it shows. Empty if that can't be told.
    std::wstring FolderPath() const {
        // "Address: C:\Users", or only the name of a folder that everyone has.
        const size_t colon = address.find(L": ");
        const std::wstring what = colon == std::wstring::npos ? address : address.substr(colon + 2);
        if (what.size() > 2 && (what[1] == L':' || what.starts_with(L"\\\\"))) {
            return what;
        }
        for (const KNOWNFOLDERID* id : {&FOLDERID_Desktop, &FOLDERID_Downloads, &FOLDERID_Documents, &FOLDERID_Pictures, &FOLDERID_Music, &FOLDERID_Videos}) {
            PWSTR path = nullptr;
            std::wstring found;
            if (SUCCEEDED(SHGetKnownFolderPath(*id, KF_FLAG_DONT_VERIFY, nullptr, &path)) && path) {
                SHFILEINFOW info{};
                if (SHGetFileInfoW(path, 0, &info, sizeof(info), SHGFI_DISPLAYNAME) && what == info.szDisplayName) {
                    found = path;
                }
            }
            CoTaskMemFree(path);
            if (!found.empty()) {
                return found;
            }
        }
        return L"";
    }

    void Choose(size_t which, int item) {
        if (which < choices.size() && item >= 0 && item < (int)choices[which].items.size()) {
            const HWND box = choices[which].box;
            choices[which].chosen = item;
            Ask(box, CB_SETCURSEL, item);
            const int id = GetDlgCtrlID(box);
            for (UINT code : {CBN_SELENDOK, CBN_SELCHANGE}) {
                Ask(GetParent(box), WM_COMMAND, MAKEWPARAM(id, code), (LPARAM)box);
            }
        }
    }
    std::wstring NameNow() const { return TextOf(m_name); }

    void Accept(const std::wstring& text) {
        // Like someone who types: only then the dialog looks at what's written there,
        // and doesn't take the name that the app gave it.
        Ask(m_name, EM_SETSEL, 0, -1);
        Ask(m_name, EM_REPLACESEL, TRUE, (LPARAM)text.c_str());
        if (TextOf(m_name) != text) {
            Ask(m_name, WM_SETTEXT, 0, (LPARAM)text.c_str());
        }
        Ask(m_name, EM_SETMODIFY, TRUE);
        PostMessageW(window, WM_COMMAND, MAKEWPARAM(IDOK, BN_CLICKED), (LPARAM)m_ok);
    }
    void Cancel() const { PostMessageW(window, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), (LPARAM)GetDlgItem(window, IDCANCEL)); }

   private:
    bool Under(HWND w, int id) const {
        for (HWND up = GetParent(w); up && up != window; up = GetParent(up)) {
            if (GetDlgCtrlID(up) == id) {
                return true;
            }
        }
        return false;
    }
    bool InAddress(HWND w) const {
        for (HWND up = GetParent(w); up && up != window; up = GetParent(up)) {
            const std::wstring name = ClassOf(up);
            if (name == L"ReBarWindow32" || name == L"WorkerW" || name == L"Address Band Root" || name == L"UniversalSearchBand") {
                return true;
            }
        }
        return false;
    }

    HWND m_ok = nullptr, m_name = nullptr;
};

}  // namespace dialogs
