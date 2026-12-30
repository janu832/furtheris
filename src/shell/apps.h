// What's in the dock: pinned apps, and the ones with open windows.
#pragma once
#include "../core/join.h"
#include "../core/pack.h"
#include "../core/base.h"
#include "../core/settings.h"
#include "own_apps.h"
#include "icon_set.h"
#include "squirrel.h"

#include <commoncontrols.h>
#include <propkey.h>
#include <propsys.h>
#include <shlwapi.h>
#include <shobjidl.h>

#include <condition_variable>
#include <map>
#include <thread>

namespace icon_styles {
struct Glyph;
}
struct IconImage {
    int size = 0;
    std::vector<uint32_t> pixels;  // Premultiplied BGRA.
    bool fullBleed = false;        // Fills the whole shape by itself.
    enum Drawing { kSign, kObject, kFace } drawing = kSign;  // How it gets another look, see icon_styles.h.
    // That look takes a few milliseconds, so it's made ahead, by whoever loads the icon.
    mutable std::shared_ptr<const icon_styles::Glyph> made;
    mutable int madeFor = -1;
    bool keep = false;  // Also after it has been used once.
    std::shared_ptr<const pack::Packed> packed;  // Instead of `pixels`, which are only needed for the next look.
    bool IsWhole() const { return packed || !pixels.empty(); }
};

namespace icon_styles {
inline void (*g_makeAhead)(const std::shared_ptr<IconImage>&) = nullptr;  // Set in icon_styles.h.
}

struct AppItem {
    std::wstring key;     // Lowercase path or AppUserModelID.
    std::wstring name;
    std::wstring launch;  // For ShellExecute.
    std::shared_ptr<IconImage> icon;
    std::vector<HWND> windows;  // From the top one down.
    bool pinned = false;
    bool trash = false;
};

inline std::wstring Lower(std::wstring s) {
    CharLowerBuffW(s.data(), (DWORD)s.size());
    return s;
}

inline std::wstring FileName(const std::wstring& path) {
    return path.substr(path.find_last_of(L'\\') + 1);
}

// Windows puts icons that are only small in the middle of a thin frame. Takes it off.
inline void TakeFrameOff(int n, std::vector<uint32_t>& px) {
    int left = n, top = n, right = -1, bottom = -1;
    auto seen = [&](int x, int y) { return (px[(size_t)y * n + x] >> 24) > 40; };
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            if (seen(x, y)) {
                left = std::min(left, x), right = std::max(right, x), top = std::min(top, y), bottom = std::max(bottom, y);
            }
        }
    }
    const int rim = std::max(2, n / 64), from = n * 3 / 10, to = n - from;
    if (n < 96 || right - left < n * 7 / 10 || bottom - top < n * 7 / 10) {
        return;
    }
    int sides[4] = {}, middle = 0;
    for (int y = top; y <= bottom; y++) {
        for (int x = left; x <= right; x++) {
            if (!seen(x, y)) {
                continue;
            }
            const bool on[] = {x < left + rim, x > right - rim, y < top + rim, y > bottom - rim};
            for (int i = 0; i < 4; i++) {
                sides[i] += on[i];
            }
            if (!on[0] && !on[1] && !on[2] && !on[3]) {
                if (x < from || x >= to || y < from || y >= to) {
                    return;  // A picture.
                }
                middle++;
            }
        }
    }
    if (!middle || *std::min_element(sides, sides + 4) < n * 6 / 10) {
        return;
    }
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            if (x < from || x >= to || y < from || y >= to) {
                px[(size_t)y * n + x] = 0;
            }
        }
    }
}

// Cuts off empty margins, and finds out whether the icon needs a tile.
// `edge` is how solid something has to be to count.
inline std::shared_ptr<IconImage> PrepareIcon(int w, int h, std::vector<uint32_t> px, uint32_t edge = 12) {
    bool anyAlpha = std::any_of(px.begin(), px.end(), [](uint32_t c) { return c >> 24; });
    if (!anyAlpha) {
        for (uint32_t& c : px) {
            c |= 0xFF000000;
        }
    }
    Premultiply(px);
    if (w == h) {
        TakeFrameOff(w, px);
    }
    int left = w, top = h, right = -1, bottom = -1;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            if ((px[y * w + x] >> 24) > edge) {
                left = std::min(left, x), right = std::max(right, x);
                top = std::min(top, y), bottom = std::max(bottom, y);
            }
        }
    }
    if (right < left) {
        return nullptr;
    }
    int size = std::max(right - left, bottom - top) + 1;
    int x0 = left - (size - (right - left + 1)) / 2;
    int y0 = top - (size - (bottom - top + 1)) / 2;
    auto icon = std::make_shared<IconImage>();
    icon->size = size;
    icon->pixels.assign((size_t)size * size, 0);
    int solid = 0, inside = 0;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            int sx = x + x0, sy = y + y0;
            uint32_t c = sx >= 0 && sy >= 0 && sx < w && sy < h ? px[sy * w + sx] : 0;
            icon->pixels[y * size + x] = c;
            float u = std::fabs((x + 0.5f) / size * 2 - 1), v = std::fabs((y + 0.5f) / size * 2 - 1);
            if (std::pow(u, 5.0f) + std::pow(v, 5.0f) < 0.92f) {
                inside++;
                solid += (c >> 24) > 245;
            }
        }
    }
    icon->fullBleed = solid > inside * 0.985f;
    return icon;
}

// One that Furtheris comes with, without what's empty around it.
inline std::shared_ptr<IconImage> LoadFromSet(int number, int size = 256) {
    std::vector<uint32_t> pixels = icon_set::Read(number, size);
    if (pixels.empty()) {
        return nullptr;
    }
    // Most have the shape of a tile already, with a shadow around it.
    auto icon = PrepareIcon(size, size, pixels, 225);
    if (!icon || !icon->fullBleed) {
        icon = PrepareIcon(size, size, std::move(pixels));
    }
    if (icon) {
        const std::wstring name = icon_set::kNames[number - icon_set::kFirst];
        icon->drawing = name == L"finder" ? IconImage::kFace : name == L"disk" || name == L"folder" ? IconImage::kObject : IconImage::kSign;
    }
    return icon;
}

inline std::shared_ptr<IconImage> LoadIconOf(IShellItem* item, int size = 256) {
    ComPtr<IShellItemImageFactory> factory;
    HBITMAP bitmap = nullptr;
    if (!item || FAILED(item->QueryInterface(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->GetImage({size, size}, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &bitmap))) {
        return nullptr;
    }
    BITMAP bm{};
    GetObjectW(bitmap, sizeof(bm), &bm);
    if (bm.bmWidth < 16 || bm.bmHeight < 16) {
        DeleteObject(bitmap);
        return nullptr;
    }
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), bm.bmWidth, -bm.bmHeight, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    std::vector<uint32_t> px((size_t)bm.bmWidth * bm.bmHeight);
    HDC dc = GetDC(nullptr);
    int lines = GetDIBits(dc, bitmap, 0, bm.bmHeight, px.data(), &info, DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc);
    DeleteObject(bitmap);
    return lines ? PrepareIcon(bm.bmWidth, bm.bmHeight, std::move(px)) : nullptr;
}

inline std::shared_ptr<IconImage> FromHandle(HICON icon) {
    ICONINFO parts{};
    if (!GetIconInfo(icon, &parts)) {
        return nullptr;
    }
    BITMAP bm{};
    std::vector<uint32_t> px;
    if (parts.hbmColor && GetObjectW(parts.hbmColor, sizeof(bm), &bm) && bm.bmWidth >= 16 && bm.bmHeight >= 16) {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), bm.bmWidth, -bm.bmHeight, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        px.resize((size_t)bm.bmWidth * bm.bmHeight);
        HDC dc = GetDC(nullptr);
        if (!GetDIBits(dc, parts.hbmColor, 0, bm.bmHeight, px.data(), &info, DIB_RGB_COLORS) || std::none_of(px.begin(), px.end(), [](uint32_t p) { return p >> 24; })) {
            px.clear();
        }
        ReleaseDC(nullptr, dc);
    }
    DeleteObject(parts.hbmColor);
    DeleteObject(parts.hbmMask);
    return px.empty() ? nullptr : PrepareIcon(bm.bmWidth, bm.bmHeight, std::move(px));
}

// One of those that are in a file.
inline std::shared_ptr<IconImage> IconIn(PCWSTR file, int which, int size = 256) {
    HICON handle = nullptr;
    if (SHDefExtractIconW(file, which, 0, &handle, nullptr, size) != S_OK || !handle) {
        return nullptr;
    }
    auto icon = FromHandle(handle);
    DestroyIcon(handle);
    return icon;
}

inline std::wstring NameOf(IShellItem* item) {
    PWSTR text = nullptr;
    std::wstring name;
    if (item && SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &text))) {
        name = text;
        CoTaskMemFree(text);
    }
    for (const wchar_t* end : {L".lnk", L".exe"}) {
        if (name.size() > 4 && Lower(name.substr(name.size() - 4)) == end) {
            name.resize(name.size() - 4);
        }
    }
    return name;
}

inline bool IsCloaked(HWND window) {
    DWORD cloaked = 0;
    return SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked;
}

// Our apps look like the ones of Windows that they're there for. The icons are taken from
// the Windows that it runs on, so none of them comes with Furtheris. Null if there's none.
inline std::shared_ptr<IconImage> WindowsIcon(const std::wstring& key, int size = 256) {
    static const std::pair<PCWSTR, PCWSTR> all[] = {
        {own::kFiles, L"%windir%\\explorer.exe"},
        {own::kNotes, L"Microsoft.WindowsNotepad_8wekyb3d8bbwe!App"},
        {own::kNotes, L"%windir%\\System32\\notepad.exe"},
        {own::kViewer, L"Microsoft.Windows.Photos_8wekyb3d8bbwe!App"},
        {own::kCalendar, L"microsoft.windowscommunicationsapps_8wekyb3d8bbwe!microsoft.windowslive.calendar"},
        {own::kWeather, L"Microsoft.BingWeather_8wekyb3d8bbwe!App"},
        {own::kReminders, L"Microsoft.Todos_8wekyb3d8bbwe!App"},
        {own::kClock, L"Microsoft.WindowsAlarms_8wekyb3d8bbwe!App"},
        {own::kCalculator, L"Microsoft.WindowsCalculator_8wekyb3d8bbwe!App"},
        {own::kActivity, L"%windir%\\System32\\Taskmgr.exe"},
        {own::kSystem, L"windows.immersivecontrolpanel_cw5n1h2txyewy!microsoft.windows.immersivecontrolpanel"},
    };
    if (g_studio) {
        return nullptr;
    }
    for (const auto& [app, where] : all) {
        if (key != app) {
            continue;
        }
        WCHAR path[MAX_PATH] = L"";
        ExpandEnvironmentStringsW(where, path, ARRAYSIZE(path));
        ComPtr<IShellItem> item;
        const std::wstring name = wcschr(where, L'!') ? L"shell:AppsFolder\\" + std::wstring(where) : path;
        if (SUCCEEDED(SHCreateItemFromParsingName(name.c_str(), nullptr, IID_PPV_ARGS(&item)))) {
            if (auto icon = LoadIconOf(item.Get(), size)) {
                // These are things, and not a sign on a background.
                if (key == own::kFiles || key == own::kNotes) {
                    icon->drawing = IconImage::kObject;
                }
                return icon;
            }
        }
        if (auto icon = wcschr(where, L'!') ? nullptr : IconIn(path, 0, size)) {
            return icon;
        }
    }
    return nullptr;
}

// Of one of our apps, also when nothing else has loaded it.
inline std::shared_ptr<IconImage> OwnIcon(const std::wstring& key) {
    static std::map<std::wstring, std::shared_ptr<IconImage>> all;
    std::shared_ptr<IconImage>& icon = all[key];
    if (!icon && !(icon = WindowsIcon(key))) {
        if (std::vector<uint32_t> pixels = own::DrawIcon(key); !pixels.empty()) {
            icon = PrepareIcon(256, 256, std::move(pixels));
        }
    }
    return icon;
}

// Whether a window would be on the taskbar.
inline bool IsAppWindow(HWND window) {
    if (!IsWindowVisible(window) || IsCloaked(window) || film::Theirs(window)) {
        return false;
    }
    LONG ex = GetWindowLongW(window, GWL_EXSTYLE);
    if (!(ex & WS_EX_APPWINDOW) && ((ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) || GetWindow(window, GW_OWNER))) {
        return false;
    }
    WCHAR name[64] = L"";
    GetClassNameW(window, name, ARRAYSIZE(name));
    return GetWindowTextLengthW(window) > 0 && wcscmp(name, L"Progman") != 0 && wcscmp(name, L"WorkerW") != 0;
}

// Whether a window belongs to an item. An app from the Store can also be
// pinned by a path: the one in its own folder, which has the version in it, or
// the old one in the Windows folder. `exe` is empty for other apps.
inline bool IsSameApp(const std::wstring& item, const std::wstring& key, const std::wstring& exe) {
    return item == key || (!exe.empty() && item.find(L'\\') != std::wstring::npos && FileName(item) == FileName(exe) &&
                           (item.find(L"\\windowsapps\\") != std::wstring::npos || item.find(L":\\windows\\") == 1));
}

// Watches apps on a thread of its own, as loading icons can take a while.
class AppWatcher {
   public:
    void Start() {
        m_thread = std::thread([this] { Run(); });
    }
    void Stop() {
        {
            std::lock_guard lock(m_mutex);
            m_stop = true;
        }
        m_wake.notify_all();
        if (m_thread.joinable()) {
            JoinThread(m_thread);
        }
    }
    // Returns whether `items` were replaced with newer ones.
    bool Take(std::vector<AppItem>& items) {
        std::lock_guard lock(m_mutex);
        if (!m_fresh) {
            return false;
        }
        m_fresh = false;
        items = m_items;
        return true;
    }
    void Hurry() {
        m_wake.notify_all();
    }
    // Replaces what's always in the dock, and remembers it.
    void SetPinned(std::vector<AppItem> items) {
        std::string text;
        for (auto& item : items) {
            item.pinned = true;
            item.windows.clear();
            text += Utf8(item.key + L"\t" + item.launch + L"\n");
        }
        WriteFileText(PinsFile(), text, false);
        std::lock_guard lock(m_mutex);
        m_newPinned = std::move(items);
        m_pinsChanged = true;
        m_wake.notify_all();
    }

   private:
    struct Known {
        std::wstring name;
        std::shared_ptr<IconImage> icon;
    };

    void Run() {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        LoadPinned();
        std::wstring last;
        std::unique_lock lock(m_mutex);
        while (!m_stop) {
            if (m_pinsChanged) {
                m_pinsChanged = false;
                m_pinned = m_newPinned;
            }
            lock.unlock();
            LookAtBin();
            std::vector<AppItem> items = Collect();
            std::wstring signature = Format(L"%d\n", m_binFull);
            for (auto& item : items) {
                signature += item.key + (item.pinned ? L"+" : L"");
                for (HWND window : item.windows) {
                    signature += Format(L"|%p", window);
                }
                signature += L'\n';
            }
            lock.lock();
            if (signature != last) {
                last = signature;
                m_items = std::move(items);
                m_fresh = true;
            }
            if (!m_pinsChanged) {
                m_wake.wait_for(lock, std::chrono::milliseconds(g_asleep ? 3000 : 350));
            }
        }
        lock.unlock();
        m_known.clear();
        m_pinned.clear();
        CoUninitialize();
    }

    static std::wstring PinsFile() {
        return DataFolder() + L"\\pins.txt";
    }

    void LoadPinned() {
        if (!LoadOwnPins()) {
            LoadTaskbarPins();
        }
        RemoveOwnApps();
        ComPtr<IShellItem> bin;
        if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_RecycleBinFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&bin)))) {
            m_bin.name = NameOf(bin.Get());
            m_bin.icon = LoadIconOf(bin.Get());
        }
        if (g_studio) {
            AppItem drawn;
            drawn.key = L"studio:bin", drawn.launch = DataFolder() + L"\\bin.raw";
            Describe(drawn, L"");
            m_bin.icon = drawn.icon;
        }
        if (!m_bin.icon) {
            m_bin.icon = EmptyIcon();
        }
        m_bin.key = L"*bin";
        m_bin.launch = L"shell:RecycleBinFolder";
        m_bin.trash = true;
        LookAtBin();
    }

    // The bin of Windows looks different when there's something in it.
    void LookAtBin() {
        if (g_studio || GetTickCount64() < m_binAt) {
            return;
        }
        m_binAt = GetTickCount64() + 4000;
        SHQUERYRBINFO in{};
        in.cbSize = sizeof(in);
        if (FAILED(SHQueryRecycleBinW(nullptr, &in)) || m_binFull == (in.i64NumItems > 0 ? 1 : 0)) {
            return;
        }
        m_binFull = in.i64NumItems > 0 ? 1 : 0;
        SHSTOCKICONINFO where{};
        where.cbSize = sizeof(where);
        if (SUCCEEDED(SHGetStockIconInfo(m_binFull ? SIID_RECYCLERFULL : SIID_RECYCLER, SHGSI_ICONLOCATION, &where))) {
            if (auto icon = IconIn(where.szPath, where.iIcon)) {
                m_bin.icon = std::move(icon);
            }
        }
    }

    // Ours were there in versions 0.3 to 0.5. The real ones of Windows are
    // what's wanted, so they leave once. They can be put back by hand.
    void RemoveOwnApps() {
        const std::wstring file = DataFolder() + L"\\settings.ini";
        const int was = GetPrivateProfileIntW(L"dock", L"ownapps", 0, file.c_str());
        if (was == 5) {
            return;
        }
        WritePrivateProfileStringW(L"dock", L"ownapps", L"5", file.c_str());
        bool changed = was > 0 && was < 4 && std::erase_if(m_pinned, [](const AppItem& item) { return item.key == own::kFiles || item.key == own::kNotes; });
        // Since 0.11 there's a way to all apps, next to the files.
        if (std::none_of(m_pinned.begin(), m_pinned.end(), [](const AppItem& item) { return item.key == own::kAll; })) {
            AppItem all;
            all.key = all.launch = own::kAll;
            all.pinned = true;
            Describe(all, all.launch);
            m_pinned.insert(m_pinned.begin() + std::min<size_t>(1, m_pinned.size()), std::move(all));
            changed = true;
        }
        if (changed) {
            std::string text;
            for (auto& item : m_pinned) {
                text += Utf8(item.key + L"\t" + item.launch + L"\n");
            }
            WriteFileText(PinsFile(), text, false);
        }
    }

    // False before anything was changed in the dock.
    bool LoadOwnPins() {
        HANDLE file = CreateFileW(PinsFile().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                  OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            return false;
        }
        std::string text(std::min<DWORD>(GetFileSize(file, nullptr), 1 << 20), '\0');
        DWORD read = 0;
        ReadFile(file, text.data(), (DWORD)text.size(), &read, nullptr);
        CloseHandle(file);
        text.resize(read);
        const std::wstring all = Wide(text);
        for (size_t start = 0; start < all.size();) {
            size_t end = std::min(all.find(L'\n', start), all.size());
            const std::wstring line = all.substr(start, end - start);
            start = end + 1;
            const size_t tab = line.find(L'\t');
            if (tab == std::wstring::npos || tab == 0) {
                continue;
            }
            AppItem item;
            item.key = line.substr(0, tab);
            item.launch = line.substr(tab + 1);
            item.pinned = true;
            if (squirrel::App app; squirrel::Is(item.launch, app)) {
                item.key = Lower(app.home + app.name);
                item.launch = squirrel::Newest(item.launch);
            }
            // The shortcut may have been removed from the taskbar since.
            if (item.launch.find(L":\\") == 1 && !PathFileExistsW(item.launch.c_str())) {
                if (!PathFileExistsW(item.key.c_str())) {
                    continue;
                }
                item.launch = item.key;
            }
            Describe(item, item.launch);
            m_pinned.push_back(std::move(item));
        }
        return true;
    }

    void LoadTaskbarPins() {
        PWSTR roaming = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming))) {
            std::wstring folder = std::wstring(roaming) +
                                  L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar\\";
            CoTaskMemFree(roaming);
            WIN32_FIND_DATAW found;
            HANDLE find = FindFirstFileW((folder + L"*.lnk").c_str(), &found);
            if (find != INVALID_HANDLE_VALUE) {
                do {
                    AddPinned(folder + found.cFileName);
                } while (FindNextFileW(find, &found));
                FindClose(find);
            }
        }
        std::wstring explorer = ExplorerPath();
        auto at = std::find_if(m_pinned.begin(), m_pinned.end(),
                               [&](const AppItem& item) { return item.key == Lower(explorer); });
        if (at == m_pinned.end()) {
            AppItem item;
            item.key = Lower(explorer);
            item.launch = explorer;
            item.pinned = true;
            Describe(item, explorer);
            m_pinned.insert(m_pinned.begin(), item);
        } else {
            std::rotate(m_pinned.begin(), at, at + 1);
        }
    }

    static bool IsNotepad(const std::wstring& key) {
        const PCWSTR ours = own::InsteadOf(key);
        return ours && wcscmp(ours, own::kNotes) == 0;
    }

    static std::shared_ptr<IconImage> EmptyIcon() {
        auto icon = std::make_shared<IconImage>();
        icon->size = 1;
        icon->pixels = {0};
        return icon;
    }

    static std::wstring ExplorerPath() {
        WCHAR windows[MAX_PATH];
        GetWindowsDirectoryW(windows, MAX_PATH);
        return std::wstring(windows) + L"\\explorer.exe";
    }

    void AddPinned(const std::wstring& path) {
        ComPtr<IShellLinkW> link;
        ComPtr<IPersistFile> file;
        if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) ||
            FAILED(link.As(&file)) || FAILED(file->Load(path.c_str(), STGM_READ))) {
            return;
        }
        WCHAR target[MAX_PATH] = L"", arguments[1024] = L"";
        link->GetPath(target, MAX_PATH, nullptr, 0);
        link->GetArguments(arguments, ARRAYSIZE(arguments));
        std::wstring exe = target;
        AppItem item;
        // Apps that install themselves with Squirrel, like Discord.
        const wchar_t* start = StrStrIW(arguments, L"--processStart ");
        if (Lower(FileName(exe)) == L"update.exe" && start) {
            std::wstring name = start + 15;
            name = name.substr(0, name.find(L' '));
            name.erase(std::remove(name.begin(), name.end(), L'"'), name.end());
            m_squirrel[Lower(exe.substr(0, exe.size() - 10))] = Lower(name);
            exe = exe.substr(0, exe.size() - 10) + name;
        }
        if (exe.empty()) {
            // File Explorer's own shortcut doesn't have a path.
            ComPtr<IPropertyStore> store;
            std::wstring id = link.As(&store) == S_OK ? AppId(store.Get()) : L"";
            exe = id.empty() || id == L"Microsoft.Windows.Explorer" ? ExplorerPath() : id;
        }
        item.key = Lower(exe);
        item.launch = path;
        item.pinned = true;
        for (auto& other : m_pinned) {
            if (other.key == item.key) {
                return;
            }
        }
        Describe(item, path);
        if (item.icon) {
            m_pinned.push_back(item);
        }
    }

    static std::wstring AppId(IPropertyStore* store) {
        PROPVARIANT value;
        PropVariantInit(&value);
        std::wstring id;
        if (SUCCEEDED(store->GetValue(PKEY_AppUserModel_ID, &value)) && value.vt == VT_LPWSTR && value.pwszVal) {
            id = value.pwszVal;
        }
        PropVariantClear(&value);
        return id;
    }

    void Describe(AppItem& item, const std::wstring& source) {
        Known& known = m_known[item.key];
        const bool isNew = !known.icon;
        if (!known.icon && g_studio && item.key.starts_with(L"studio:")) {
            known.name = item.key.substr(7);
            ComPtr<IStream> stream;
            if (SUCCEEDED(SHCreateStreamOnFileEx(item.launch.c_str(), STGM_READ, 0, FALSE, nullptr, &stream))) {
                std::vector<uint32_t> pixels(256 * 256);  // Straight from a drawing program.
                if (SUCCEEDED(stream->Read(pixels.data(), 256 * 256 * 4, nullptr))) {
                    known.icon = PrepareIcon(256, 256, std::move(pixels));
                }
            }
        }
        if (!known.icon && item.key.starts_with(L"furtheris:")) {
            known.name = own::NameOf(item.key);
            known.icon = WindowsIcon(item.key);
            std::vector<uint32_t> pixels = known.icon ? std::vector<uint32_t>{} : own::DrawIcon(item.key);
            if (!pixels.empty()) {
                known.icon = PrepareIcon(256, 256, std::move(pixels));
            }
        }
        if (!known.icon) {
            ComPtr<IShellItem> shellItem;
            SHCreateItemFromParsingName(source.c_str(), nullptr, IID_PPV_ARGS(&shellItem));
            known.name = NameOf(shellItem.Get());
            known.icon = LoadIconOf(shellItem.Get());
            if (Lower(FileName(source)).ends_with(L".exe")) {
                std::wstring description = FileDescription(source);
                if (!description.empty()) {
                    known.name = description;
                }
            }
        }
        if (!known.icon) {
            // An empty tile is better than nothing.
            known.icon = EmptyIcon();
        }
        if (isNew) {
            if (icon_styles::g_makeAhead) {
                icon_styles::g_makeAhead(known.icon);
            }
        }
        item.name = known.name;
        item.icon = known.icon;
    }

    static std::wstring FileDescription(const std::wstring& path) {
        DWORD ignored, size = GetFileVersionInfoSizeW(path.c_str(), &ignored);
        std::vector<BYTE> data(size);
        struct {
            WORD language, codepage;
        }* translation = nullptr;
        UINT length = 0;
        if (!size || !GetFileVersionInfoW(path.c_str(), 0, size, data.data()) ||
            !VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", (void**)&translation, &length) ||
            length < 4) {
            return L"";
        }
        PWSTR text = nullptr;
        std::wstring query = Format(L"\\StringFileInfo\\%04x%04x\\FileDescription", translation->language,
                                    translation->codepage);
        return VerQueryValueW(data.data(), query.c_str(), (void**)&text, &length) && length > 1 ? text : L"";
    }

    // Finds which app a window is from. `store` is the path of an app from the Store.
    bool Identify(HWND window, std::wstring& key, std::wstring& source, std::wstring& store) {
        key = source = own::KeyOf(window);
        if (!key.empty()) {
            return true;
        }
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!process) {
            return false;
        }
        WCHAR path[1024] = L"", id[256] = L"";
        DWORD size = ARRAYSIZE(path);
        UINT32 idSize = ARRAYSIZE(id);
        QueryFullProcessImageNameW(process, 0, path, &size);
        static auto getId = (LONG(WINAPI*)(HANDLE, UINT32*, PWSTR))(void*)GetProcAddress(
            GetModuleHandleW(L"kernel32.dll"), "GetApplicationUserModelId");
        bool packaged = getId && getId(process, &idSize, id) == ERROR_SUCCESS;
        CloseHandle(process);
        std::wstring exe = path;
        std::wstring lower = Lower(exe);
        if (lower.ends_with(L"\\applicationframehost.exe")) {
            ComPtr<IPropertyStore> properties;
            if (SUCCEEDED(SHGetPropertyStoreForWindow(window, IID_PPV_ARGS(&properties)))) {
                std::wstring frameId = AppId(properties.Get());
                packaged = !frameId.empty();
                wcsncpy_s(id, frameId.c_str(), _TRUNCATE);
            }
        }
        if (packaged && id[0]) {
            key = Lower(id);
            source = std::wstring(L"shell:AppsFolder\\") + id;
            store = lower.ends_with(L"\\applicationframehost.exe") ? L"" : lower;
            return true;
        }
        for (auto& [folder, name] : m_squirrel) {
            if (lower.starts_with(folder) && lower.ends_with(L"\\" + name)) {
                key = folder + name;
                source = exe;
                return true;
            }
        }
        if (squirrel::App app; squirrel::Is(exe, app)) {
            key = Lower(app.home + app.name);
            source = exe;
            return true;
        }
        key = lower;
        source = exe;
        return !exe.empty();
    }

    std::vector<AppItem> Collect() {
        std::vector<HWND> windows;
        EnumWindows(
            [](HWND window, LPARAM param) {
                if (IsAppWindow(window)) {
                    ((std::vector<HWND>*)param)->push_back(window);
                }
                return TRUE;
            },
            (LPARAM)&windows);

        std::vector<AppItem> items = m_pinned;
        // Only one of them: ours, or the one of Windows.
        const bool ours = g_settings.files;
        const std::wstring explorer = ExplorerPath(), theirs = Lower(explorer);
        bool there = false;
        std::erase_if(items, [&](AppItem& item) {
            if (item.key != theirs && item.key != own::kFiles) {
                return false;
            }
            item.key = ours ? std::wstring(own::kFiles) : theirs;
            item.launch = ours ? std::wstring(own::kFiles) : explorer;
            Describe(item, item.launch);
            return std::exchange(there, true);
        });
        // The same for the Notepad.
        const bool notes = g_settings.ownApps;
        there = std::any_of(items.begin(), items.end(), [](const AppItem& item) { return item.key == own::kNotes; });
        std::erase_if(items, [&](AppItem& item) {
            if (!notes || !IsNotepad(item.key)) {
                return false;
            }
            item.key = item.launch = own::kNotes;
            Describe(item, item.launch);
            return std::exchange(there, true);
        });
        std::vector<AppItem> open;
        for (HWND window : windows) {
            std::wstring key, source, store;
            if (!Identify(window, key, source, store)) {
                continue;
            }
            if (ours && key == theirs) {
                key = source = own::kFiles;
                store.clear();
            }
            if (notes && (IsNotepad(key) || IsNotepad(store))) {
                key = source = own::kNotes;
                store.clear();
            }
            auto match = [&](const AppItem& item) { return IsSameApp(item.key, key, store); };
            auto at = std::find_if(items.begin(), items.end(), match);
            if (at != items.end()) {
                at->windows.push_back(window);
                continue;
            }
            at = std::find_if(open.begin(), open.end(), match);
            if (at != open.end()) {
                at->windows.push_back(window);
                continue;
            }
            AppItem item;
            item.key = key;
            item.launch = source;
            Describe(item, source);
            item.windows.push_back(window);
            open.push_back(std::move(item));
        }
        // In the order they were opened in, not in the order of windows.
        for (auto& item : open) {
            if (std::find(m_order.begin(), m_order.end(), item.key) == m_order.end()) {
                m_order.push_back(item.key);
            }
        }
        std::erase_if(m_order, [&](const std::wstring& key) {
            return std::none_of(open.begin(), open.end(), [&](auto& item) { return item.key == key; });
        });
        for (auto& key : m_order) {
            items.push_back(*std::find_if(open.begin(), open.end(), [&](auto& item) { return item.key == key; }));
        }
        items.push_back(m_bin);
        return items;
    }

    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_stop = false;
    bool m_fresh = false;
    bool m_pinsChanged = false;
    std::vector<AppItem> m_newPinned;
    std::vector<AppItem> m_items;

    // Only used on the thread.
    std::vector<AppItem> m_pinned;
    AppItem m_bin;
    int m_binFull = -1;
    ULONGLONG m_binAt = 0;
    std::map<std::wstring, Known> m_known;
    std::map<std::wstring, std::wstring> m_squirrel;
    std::vector<std::wstring> m_order;
};
