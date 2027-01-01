// AirDrop between this computer and phones: its window with the code to scan and the
// phones that are there, the question about files that come, and how far they are.
// The files themselves go through src/airdrop.
#pragma once
#include <shobjidl.h>

#include "../airdrop/host.h"
#include "../airdrop/open.h"
#include "../airdrop/qr.h"
#include "../apps/zip.h"
#include "../core/away.h"
#include "../core/chime.h"
#include "../core/window_buttons.h"
#include "island_cards.h"
#include "panel.h"

namespace airdrop {

inline std::wstring DownloadsFolder() {
    PWSTR path = nullptr;
    const std::wstring found = SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &path)) ? path : DataFolder();
    CoTaskMemFree(path);
    return found;
}
inline std::wstring PackedFolder() {
    WCHAR temp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, temp);
    return std::wstring(temp) + L"Furtheris AirDrop";
}
inline void CleanPacked() {
    WIN32_FIND_DATAW data;
    const HANDLE find = FindFirstFileW((PackedFolder() + L"\\*.zip").c_str(), &data);
    for (BOOL more = find != INVALID_HANDLE_VALUE; more; more = FindNextFileW(find, &data)) {
        DeleteFileW((PackedFolder() + L"\\" + data.cFileName).c_str());
    }
    if (find != INVALID_HANDLE_VALUE) {
        FindClose(find);
    }
}

inline constexpr PCWSTR kPictures[] = {L".jpg", L".jpeg", L".png", L".gif", L".webp", L".heic", L".heif", L".avif", L".bmp", L".tif", L".tiff", L".dng"};
inline bool IsPicture(const std::wstring& name) {
    PCWSTR end = PathFindExtensionW(name.c_str());
    return std::any_of(std::begin(kPictures), std::end(kPictures), [&](PCWSTR one) { return _wcsicmp(one, end) == 0; });
}
inline std::wstring Pictures(size_t n) { return files::Count(n, T(L"zdjęcie"), T(L"zdjęcia"), T(L"zdjęć")); }
inline std::wstring Files_(size_t n) { return files::Count(n, T(L"plik"), T(L"pliki"), T(L"plików")); }
// "1 zdjęcie", "3 pliki".
inline std::wstring Amount(const std::vector<File>& all) {
    return std::all_of(all.begin(), all.end(), [](auto& one) { return IsPicture(one.name); }) ? Pictures(all.size()) : Files_(all.size());
}
inline std::wstring Title(const Transfer& t) {
    const bool pictures = std::all_of(t.files.begin(), t.files.end(), [](auto& one) { return IsPicture(one.name); });
    if (t.files.size() == 1) {
        return Format(pictures ? T(L"%s wysyła zdjęcie") : T(L"%s wysyła plik"), t.with.c_str());
    }
    return IsPolish() ? t.with + L" wysyła " + Amount(t.files) : Amount(t.files) + L" from " + t.with;
}
// "Sunset.jpg, 2,4 MB".
inline std::wstring About(const std::vector<File>& all) {
    unsigned long long total = 0;
    for (auto& one : all) {
        total += one.size;
    }
    return all.empty() ? L"" : all[0].name + (all.size() > 1 ? Format(L" +%zu", all.size() - 1) : L"") + L", " + files::FormatSize(total);
}
inline std::wstring Progress(const Transfer& t) {
    const int left = t.SecondsLeft();
    std::wstring text = Format(L"%d%%", (int)(t.Part() * 100));
    if (left >= 0 && t.state == Transfer::kGoing) {
        text += left < 60 ? Format(L" · %d s", std::max(left, 1)) : Format(L" · %d min", (left + 30) / 60);
    }
    return text;
}

inline void Paint(Pen& pen, const std::vector<uint32_t>& pixels, const D2D_RECT_F& r, float radius) {
    ComPtr<ID2D1Bitmap> bitmap;
    ComPtr<ID2D1BitmapBrush> brush;
    D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
    if (pixels.size() != (size_t)kThumb * kThumb || FAILED(pen.t->CreateBitmap({kThumb, kThumb}, pixels.data(), kThumb * 4, &props, &bitmap))) {
        return;
    }
    const D2D1_BITMAP_BRUSH_PROPERTIES tiles{D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR};
    const float k = (r.right - r.left) / kThumb;
    const D2D1_BRUSH_PROPERTIES at{1, {{{k, 0, 0, k, r.left, r.top}}}};
    if (SUCCEEDED(pen.t->CreateBitmapBrush(bitmap.Get(), &tiles, &at, &brush))) {
        const D2D1_ROUNDED_RECT shape{r, radius, radius};
        pen.t->FillRoundedRectangle(&shape, brush.Get());
    }
}
inline void PhoneSign(Pen& pen, float x, float y, float s, Color ink) {
    pen.Stroke({x - 8.5f * s, y - 15 * s, x + 8.5f * s, y + 15 * s}, 4 * s, ink, 1.8f * s);
    pen.Line(x - 2.6f * s, y - 11.6f * s, x + 2.6f * s, y - 11.6f * s, ink, 1.6f * s);
}

// What was chosen to be sent, looked at on a thread: files, and folders packed into one.
struct Chosen {
    std::vector<File> files;
    Thumb thumb;
    std::wstring problem;
    std::string device;  // For this one at once.
};
class Chooser {
   public:
    void Take(std::vector<std::wstring> paths, std::string device = "") {
        const unsigned turn = ++m_state->turn;
        m_state->working++;
        away::Do([state = m_state, paths = std::move(paths), device = std::move(device), turn] { Look(*state, paths, device, turn); });
    }
    void Ask(std::string device = "") {
        if (m_state->asking.exchange(true)) {
            return;
        }
        const unsigned turn = ++m_state->turn;
        m_state->working++;
        away::Do([state = m_state, device = std::move(device), turn] {
            std::vector<std::wstring> paths;
            ComPtr<IFileOpenDialog> dialog;
            ComPtr<IShellItemArray> items;
            DWORD count = 0;
            if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) && SUCCEEDED(dialog->SetOptions(FOS_ALLOWMULTISELECT | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST)) &&
                SUCCEEDED(dialog->Show(nullptr)) && SUCCEEDED(dialog->GetResults(&items)) && SUCCEEDED(items->GetCount(&count))) {
                for (DWORD i = 0; i < count; i++) {
                    ComPtr<IShellItem> item;
                    PWSTR path = nullptr;
                    if (SUCCEEDED(items->GetItemAt(i, &item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                        paths.push_back(path);
                    }
                    CoTaskMemFree(path);
                }
            }
            state->asking = false;
            paths.empty() ? (void)state->working-- : Look(*state, paths, device, turn);
        });
    }
    bool Works() const { return m_state->working > 0; }
    bool Asks() const { return m_state->asking; }
    bool Done(Chosen& chosen) {
        std::lock_guard lock(m_state->mutex);
        if (!m_state->ready) {
            return false;
        }
        chosen = std::move(m_state->chosen);
        m_state->ready = false;
        return true;
    }

   private:
    struct State {
        std::mutex mutex;
        Chosen chosen;
        bool ready = false;
        std::atomic<int> working = 0;
        std::atomic<unsigned> turn = 0;
        std::atomic<bool> asking = false;
    };
    static void Look(State& state, const std::vector<std::wstring>& paths, const std::string& device, unsigned turn) {
        Chosen chosen;
        chosen.device = device;
        for (std::wstring path : paths) {
            WIN32_FILE_ATTRIBUTE_DATA data{};
            std::wstring name = files::NameOf(path);
            if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) && (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                CreateDirectoryW(PackedFolder().c_str(), nullptr);
                const std::wstring into = PackedFolder() + L"\\" + Wide(Hex(Random(6))) + L".zip";
                zip::Writer writer(into);
                if (!writer || !writer.Add(path, name) || !writer.Finish()) {
                    chosen.problem = T(L"Nie można odczytać folderu");
                    continue;
                }
                path = into, name += L".zip";
            }
            // Asked by opening it: the size of one in the cloud, or that's being written, can be an old one.
            const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
            LARGE_INTEGER size{};
            const bool ok = file != INVALID_HANDLE_VALUE && GetFileSizeEx(file, &size);
            if (file != INVALID_HANDLE_VALUE) {
                CloseHandle(file);
            }
            if (!ok) {
                chosen.problem = T(L"Nie można odczytać pliku");
            } else if (chosen.files.size() < kMostFiles) {
                chosen.files.push_back({name, (unsigned long long)size.QuadPart, path});
            } else {
                chosen.problem = T(L"Najwyżej 500 plików naraz");
            }
        }
        if (!chosen.files.empty()) {
            chosen.thumb = PictureOf(chosen.files[0].path);
        }
        std::lock_guard lock(state.mutex);
        state.working--;
        if (turn == state.turn) {  // Or something else was chosen in the meantime.
            state.chosen = std::move(chosen), state.ready = true;
        }
    }
    // The middle of it, on white.
    static Thumb PictureOf(const std::wstring& path) {
        ComPtr<IShellItemImageFactory> factory;
        HBITMAP bitmap = nullptr;
        if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&factory))) || FAILED(factory->GetImage({256, 256}, SIIGBF_RESIZETOFIT, &bitmap))) {
            return nullptr;
        }
        BITMAP bm{};
        GetObjectW(bitmap, sizeof(bm), &bm);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), bm.bmWidth, -bm.bmHeight, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        std::vector<uint32_t> from((size_t)std::max(bm.bmWidth, 1L) * std::max(bm.bmHeight, 1L));
        HDC dc = GetDC(nullptr);
        const bool ok = bm.bmWidth > 0 && bm.bmHeight > 0 && GetDIBits(dc, bitmap, 0, bm.bmHeight, from.data(), &info, DIB_RGB_COLORS);
        ReleaseDC(nullptr, dc);
        DeleteObject(bitmap);
        if (!ok) {
            return nullptr;
        }
        if (std::all_of(from.begin(), from.end(), [](uint32_t c) { return !c; })) {
            return nullptr;
        }
        if (std::none_of(from.begin(), from.end(), [](uint32_t c) { return c >> 24; })) {
            for (uint32_t& c : from) c |= 0xFF000000;
        }
        Premultiply(from);
        const int w = bm.bmWidth, h = bm.bmHeight, side = std::min(w, h), left = (w - side) / 2, top = (h - side) / 2;
        std::vector<uint32_t> to((size_t)kThumb * kThumb);
        for (int y = 0; y < kThumb; y++) {
            for (int x = 0; x < kThumb; x++) {
                const int x0 = left + x * side / kThumb, y0 = top + y * side / kThumb, x1 = std::max(x0 + 1, left + (x + 1) * side / kThumb), y1 = std::max(y0 + 1, top + (y + 1) * side / kThumb);
                unsigned sum[4] = {}, n = 0;
                for (int v = y0; v < std::min(y1, h); v++) {
                    for (int u = x0; u < std::min(x1, w); u++, n++) {
                        const uint32_t c = from[(size_t)v * w + u];
                        for (int i = 0; i < 4; i++) sum[i] += c >> 8 * i & 255;
                    }
                }
                n = std::max(n, 1u);
                const unsigned rest = 255 - sum[3] / n;
                auto part = [&](int i) { return std::min(255u, sum[i] / n + rest); };
                to[(size_t)y * kThumb + x] = 0xFF000000 | part(2) << 16 | part(1) << 8 | part(0);
            }
        }
        return std::make_shared<const std::vector<uint32_t>>(std::move(to));
    }
    std::shared_ptr<State> m_state = std::make_shared<State>();
};

// Files that are dragged over a window.
class DropFiles : public IDropTarget {
   public:
    std::function<bool(bool over, POINT at)> over;  // Whether they'd be taken there.
    std::function<void(std::vector<std::wstring>, POINT at)> dropped;

    STDMETHODIMP QueryInterface(REFIID id, void** out) override {
        *out = id == IID_IUnknown || id == IID_IDropTarget ? this : nullptr;
        return *out ? S_OK : E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 2; }  // It lives as long as its window.
    STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP DragEnter(IDataObject* data, DWORD, POINTL at, DWORD* effect) override {
        FORMATETC files{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        m_files = data && data->QueryGetData(&files) == S_OK;
        return Say(at, effect);
    }
    STDMETHODIMP DragOver(DWORD, POINTL at, DWORD* effect) override { return Say(at, effect); }
    STDMETHODIMP DragLeave() override {
        over(false, {});
        return S_OK;
    }
    STDMETHODIMP Drop(IDataObject* data, DWORD, POINTL at, DWORD* effect) override {
        Say(at, effect);
        over(false, {});
        FORMATETC format{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM medium{};
        if (*effect == DROPEFFECT_NONE || !data || FAILED(data->GetData(&format, &medium))) {
            return S_OK;
        }
        std::vector<std::wstring> paths;
        if (const HDROP drop = (HDROP)medium.hGlobal) {
            for (UINT i = 0, n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0); i < n; i++) {
                std::wstring path(DragQueryFileW(drop, i, nullptr, 0) + 1, L'\0');
                path.resize(DragQueryFileW(drop, i, path.data(), (UINT)path.size()));
                paths.push_back(std::move(path));
            }
        }
        ReleaseStgMedium(&medium);
        if (!paths.empty()) {
            dropped(std::move(paths), {at.x, at.y});
        }
        return S_OK;
    }

   private:
    HRESULT Say(POINTL at, DWORD* effect) {
        *effect = m_files && over(true, {at.x, at.y}) ? *effect & DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }
    bool m_files = false;
};

}  // namespace airdrop

// The window. It stays while other windows are used, so that files can be dragged to it.
class AirDropPanel : public Panel {
   public:
    airdrop::Host* host = nullptr;
    airdrop::Chooser* chooser = nullptr;
    std::function<void(MenuEntries, POINT)> openMenu;

    void Open(const RECT& screen, float scale, HWND back) {
        if (!IsOpen()) {
            m_screen = screen;
            m_hot = m_down = kNone;
            m_code = false;
            m_problem.clear();
            m_scale = scale * Fitting(560 * scale, screen.bottom - screen.top - 60 * scale);
            Look();
            const float s = m_scale, w = kWidth * s, h = Arrange();
            const float x = std::round((screen.left + screen.right - w) / 2), y = std::round(screen.top + (screen.bottom - screen.top - kMost * s) * 0.42f);
            Show(x, std::max(y, screen.top + 40 * s), w, h, kMost * s, s, back);
            if (!g_testDraw || g_studio) {
                RegisterDragDrop(m_window, &m_drop);
            }
        } else {
            SetForegroundWindow(m_window);
        }
    }
    void Set(airdrop::Chosen chosen) {
        m_problem = chosen.problem;
        if (!chosen.files.empty()) {
            m_chosen = std::move(chosen);
            if (!m_chosen.device.empty()) {
                Send(m_chosen.device);
            }
        }
        Changed();
    }
    // What's there now, from the snapshot of the shell.
    void Changed() {
        if (IsOpen()) {
            Look();
            Grow(Arrange());
            Repaint();
        }
    }
    void Start() {
        m_drop.over = [this](bool over, POINT at) {
            ScreenToClient(m_window, &at);
            const int on = !over ? kNone : DeviceAt((float)at.x, (float)at.y);
            const bool in = over && In(Inside(), (float)at.x, (float)at.y);
            if (in != m_over || on != m_dropOn) {
                m_over = in, m_dropOn = on;
                Repaint();
            }
            return in;
        };
        m_drop.dropped = [this](std::vector<std::wstring> paths, POINT at) {
            ScreenToClient(m_window, &at);
            const int on = DeviceAt((float)at.x, (float)at.y);
            chooser->Take(std::move(paths), on >= kDevices ? m_devices[on - kDevices].id : "");
            Repaint();
        };
    }

   private:
    enum { kNone = -1, kClose, kPick, kClear, kShowCode, kReceive, kAllow, kSkip, kDevices = 20 };
    static constexpr float kWidth = 400, kMost = 600;
    static constexpr size_t kMostDevices = 4;

    bool KeepsOpen() const override { return true; }
    bool OnGlass(float, float) const override { return true; }  // A click on its shadow doesn't close it.
    float Radius() const override { return 26; }
    void Closed() override {
        RevokeDragDrop(m_window);
        m_over = false;
        m_chosen = {};
    }
    bool Escape() override { return false; }

    void Look() {
        using airdrop::Transfer;
        m_state = host->Now();
        m_devices = host->hub.Devices();
        std::erase_if(m_devices, [](auto& one) { return !one.here; });
        std::stable_sort(m_devices.begin(), m_devices.end(), [](auto& a, auto& b) { return a.name < b.name; });
        m_devices.resize(std::min(m_devices.size(), kMostDevices));
        m_sent.clear();
        for (auto& t : host->hub.Transfers()) {
            if (!t.in) {
                m_sent[t.device] = t;  // The latest one.
            }
        }
        if (const std::string link = host->Link(); link != m_link) {
            m_link = link;
            m_qr = link.empty() ? airdrop::Qr{} : airdrop::Qr::Of(link);
        }
    }
    // Where everything is, from the top down. Gives how high all of it is.
    float Arrange() {
        const float s = m_scale;
        float y = 52;
        m_devicesAt = m_codeAt = 0;
        if (!m_devices.empty()) {
            m_devicesAt = y;
            y += 134;
        }
        m_shows = m_state != airdrop::Host::kOn || m_devices.empty() || m_code;
        if (m_shows) {
            m_codeAt = y;
            y += m_state == airdrop::Host::kOn ? 282 : m_state == airdrop::Host::kNotAllowed ? 204 : 120;
        } else {
            m_codeAt = y;
            y += 34;
        }
        m_filesAt = y;
        return (y + 72 + 48) * s;
    }
    D2D_RECT_F Row(float top, float height, float side = 20) const {
        const D2D_RECT_F in = Inside();
        return {in.left + side * m_scale, in.top + top * m_scale, in.right - side * m_scale, in.top + (top + height) * m_scale};
    }
    V2 DeviceMiddle(int i) const {
        const D2D_RECT_F in = Inside();
        return {(in.left + in.right) / 2 + (i - (m_devices.size() - 1) / 2.0f) * 92 * m_scale, in.top + (m_devicesAt + 42) * m_scale};
    }
    int DeviceAt(float x, float y) const {
        for (int i = 0; i < (int)m_devices.size(); i++) {
            const V2 at = DeviceMiddle(i);
            if (std::fabs(x - at.x) < 45 * m_scale && y > at.y - 42 * m_scale && y < at.y + 84 * m_scale) {
                return kDevices + i;
            }
        }
        return kNone;
    }
    D2D_RECT_F Button(int which) const {
        const float s = m_scale;
        const D2D_RECT_F in = Inside(), files = Row(m_filesAt, 60);
        const float middle = (in.left + in.right) / 2;
        switch (which) {
            case kClose: return {in.left + 14 * s, in.top + 12 * s, in.left + 36 * s, in.top + 34 * s};
            case kPick: return {files.right - 12 * s - Ui::Width(T(L"Wybierz..."), 13 * s) - 28 * s, files.top + 15 * s, files.right - 12 * s, files.top + 45 * s};
            case kClear: return m_chosen.files.empty() ? D2D_RECT_F{} : D2D_RECT_F{files.right - 38 * s, files.top + 17 * s, files.right - 12 * s, files.top + 43 * s};
            case kShowCode: return m_devices.empty() || m_state != airdrop::Host::kOn ? D2D_RECT_F{} : Row(m_codeAt + (m_shows ? 254 : 2), 24, 90);
            case kAllow: return m_state != airdrop::Host::kNotAllowed ? D2D_RECT_F{} : D2D_RECT_F{middle - 100 * s, in.top + (m_codeAt + 116) * s, middle + 100 * s, in.top + (m_codeAt + 150) * s};
            case kSkip: return m_state != airdrop::Host::kNotAllowed ? D2D_RECT_F{} : D2D_RECT_F{middle - 100 * s, in.top + (m_codeAt + 156) * s, middle + 100 * s, in.top + (m_codeAt + 180) * s};
            case kReceive: return Row(m_filesAt + 76, 26, 20);
        }
        return {};
    }
    int At(float x, float y) const {
        for (int i : {kClose, m_chosen.files.empty() ? kPick : kClear, kShowCode, kAllow, kSkip, kReceive}) {
            if (In(Button(i), x, y)) {
                return i;
            }
        }
        return DeviceAt(x, y);
    }

    void Paint(Pen& pen, Color ink, bool dark) override {
        using airdrop::Host;
        const float s = m_scale;
        const D2D_RECT_F in = Inside();
        const float middle = (in.left + in.right) / 2;
        auto faint = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };
        auto lift = [&](int which) { return m_down == which && m_hot == which ? 0.10f : m_hot == which ? 0.05f : 0.0f; };
        const D2D_RECT_F close = Button(kClose);
        buttons::Paint(pen.t, 0, (close.left + close.right) / 2, (close.top + close.bottom) / 2, s, true, m_hot == kClose, m_down == kClose, dark);
        pen.Text(L"AirDrop", {in.left, in.top + 11 * s, in.right, in.top + 35 * s}, 14.5f * s, ink, true, Ui::Center);

        // The phones, each in a circle that fills up around it.
        for (int i = 0; i < (int)m_devices.size(); i++) {
            const V2 at = DeviceMiddle(i);
            const auto sent = m_sent.find(m_devices[i].id);
            const airdrop::Transfer* t = sent == m_sent.end() ? nullptr : &sent->second;
            const bool drop = m_dropOn == kDevices + i;
            pen.Dot(at.x, at.y, 32 * s, drop ? theme::Accent() : faint((dark ? 0.17f : 0.12f) + lift(kDevices + i)));
            airdrop::PhoneSign(pen, at.x, at.y, s, drop ? Color{1, 1, 1} : faint(0.85f));
            std::wstring under;
            Color color = faint(0.6f);
            if (t) {
                using T_ = airdrop::Transfer;
                if (t->state == T_::kGoing) {
                    pen.Arc(at.x, at.y, 36.5f * s, 0, 2 * glyphs::kPi, faint(0.14f), 3 * s);
                    if (t->Part() > 0.005f) {
                        pen.Arc(at.x, at.y, 36.5f * s, -glyphs::kPi / 2, -glyphs::kPi / 2 + 2 * glyphs::kPi * t->Part(), theme::Ring(), 3 * s);
                    }
                }
                const PCWSTR say[] = {T(L"Czekam..."), T(L"Wysyłanie..."), T(L"Wysłano"), T(L"Odrzucono"), T(L"Anulowano"), T(L"Nie udało się")};
                under = say[t->state];
                color = t->state == T_::kFailed || t->state == T_::kDeclined ? Color{0.96f, 0.36f, 0.36f} : color;
            }
            pen.Text(m_devices[i].name, {at.x - 45 * s, at.y + 42 * s, at.x + 45 * s, at.y + 60 * s}, 12.5f * s, ink, false, Ui::Center);
            pen.Text(under, {at.x - 45 * s, at.y + 59 * s, at.x + 45 * s, at.y + 76 * s}, 11.5f * s, color, false, Ui::Center);
        }

        // The code, or why there's none.
        const float top = in.top + m_codeAt * s;
        if (m_state == Host::kOn && m_shows && m_qr.size) {
            const float full = 188 * s, cell = std::floor(full * 0.88f / m_qr.size), size = cell * m_qr.size, x0 = std::round(middle - size / 2), y0 = std::round(top + full / 2 - size / 2);
            pen.Fill({middle - full / 2, top, middle + full / 2, top + full}, 18 * s, {1, 1, 1});
            pen.t->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
            for (int y = 0; y < m_qr.size; y++) {
                for (int x = 0; x < m_qr.size; x++) {
                    int end = x;
                    while (end < m_qr.size && m_qr.At(end, y)) end++;
                    if (end > x) {
                        const D2D_RECT_F r{x0 + x * cell, y0 + y * cell, x0 + end * cell, y0 + (y + 1) * cell};
                        pen.t->FillRectangle(&r, pen.Ink({0.04f, 0.04f, 0.06f}));
                        x = end;
                    }
                }
            }
            pen.t->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            pen.Text(T(L"Zeskanuj aparatem telefonu"), {in.left, top + full + 12 * s, in.right, top + full + 34 * s}, 15 * s, ink, true, Ui::Center);
            pen.Text(T(L"Telefon musi być w tej samej sieci Wi-Fi."), {in.left, top + full + 33 * s, in.right, top + full + 52 * s}, 12.5f * s, faint(0.62f), false, Ui::Center);
        } else if (m_state != Host::kOn) {
            PCWSTR title = T(L"Włączam..."), text = L"";
            switch (m_state) {
                case Host::kNoNetwork: title = T(L"Brak sieci"), text = T(L"Połącz komputer z tą samą siecią, w której jest telefon."); break;
                case Host::kNotAllowed: title = T(L"Zezwól na połączenia z telefonu"), text = T(L"Zapora Windows nie wpuszcza telefonów. Zgoda dotyczy tylko Furtheris i tylko tej samej sieci."); break;
                case Host::kAsking: title = T(L"Potwierdź w oknie Windows"); break;
                case Host::kFailed: title = T(L"Nie udało się włączyć"), text = T(L"Spróbuj jeszcze raz za chwilę."); break;
                default: break;
            }
            pen.Text(title, {in.left + 20 * s, top + 26 * s, in.right - 20 * s, top + 52 * s}, 16 * s, ink, true, Ui::Center);
            pen.Text(text, {in.left + 46 * s, top + 56 * s, in.right - 46 * s, top + 112 * s}, 13 * s, faint(0.66f), false, Ui::Center, true);
            if (m_state == Host::kNotAllowed) {
                const D2D_RECT_F yes = Button(kAllow);
                pen.Fill(yes, 17 * s, theme::With(theme::Accent(), 0.92f + lift(kAllow)));
                pen.Text(T(L"Zezwól..."), yes, 13.5f * s, {1, 1, 1}, true, Ui::Center);
                pen.Text(T(L"Pomiń"), Button(kSkip), 12.5f * s, faint(m_hot == kSkip ? 0.9f : 0.6f), false, Ui::Center);
            }
        }
        if (const D2D_RECT_F r = Button(kShowCode); r.right > 0) {
            pen.Text(m_shows ? T(L"Ukryj kod") : T(L"Dodaj telefon..."), r, 12.5f * s, faint(m_hot == kShowCode ? 0.95f : 0.66f), false, Ui::Center);
        }

        // What's going to be sent.
        const D2D_RECT_F files = Row(m_filesAt, 60);
        const bool whole = m_over && m_dropOn == kNone;
        pen.Fill(files, 15 * s, whole ? theme::With(theme::Accent(), 0.40f) : dark ? Color{0, 0, 0, 0.20f} : Color{1, 1, 1, 0.46f});
        const bool any = !m_chosen.files.empty();
        float left = files.left + 14 * s;
        if (any && m_chosen.thumb) {
            airdrop::Paint(pen, *m_chosen.thumb, {files.left + 10 * s, files.top + 10 * s, files.left + 50 * s, files.top + 50 * s}, 9 * s);
            left = files.left + 61 * s;
        }
        const D2D_RECT_F action = Button(any ? kClear : kPick);
        const std::wstring first = any ? airdrop::About(m_chosen.files) : chooser->Works() ? T(L"Przygotowuję pliki...") : T(L"Przeciągnij tu pliki");
        const std::wstring second = !m_problem.empty() ? m_problem : !any ? T(L"żeby wysłać je na telefon") : m_devices.empty() ? T(L"Zeskanuj kod, żeby wysłać") : T(L"Kliknij telefon, żeby wysłać");
        pen.Text(first, {left, files.top + 11 * s, action.left - 8 * s, files.top + 31 * s}, 13.5f * s, ink, any);
        pen.Text(second, {left, files.top + 30 * s, action.left - 8 * s, files.top + 49 * s}, 12 * s, m_problem.empty() ? faint(0.6f) : Color{0.96f, 0.36f, 0.36f});
        if (any) {
            const float x = (action.left + action.right) / 2, y = (action.top + action.bottom) / 2, d = 4 * s;
            pen.Dot(x, y, 11 * s, faint(0.13f + lift(kClear)));
            pen.Line(x - d, y - d, x + d, y + d, faint(0.8f), 1.5f * s), pen.Line(x - d, y + d, x + d, y - d, faint(0.8f), 1.5f * s);
        } else {
            pen.Fill(action, 15 * s, faint((dark ? 0.16f : 0.10f) + lift(kPick)));
            pen.Text(T(L"Wybierz..."), action, 13 * s, ink, false, Ui::Center);
        }

        // Like "Allow me to be discovered by".
        const std::wstring who = std::wstring(T(L"Odbieraj:")) + L" ", when = g_settings.airdrop ? T(L"zawsze od zeskanowanych telefonów") : T(L"gdy to okno jest otwarte");
        const float w1 = Ui::Width(who, 12.5f * s), w2 = Ui::Width(when, 12.5f * s), x = middle - (w1 + w2 + 14 * s) / 2;
        const D2D_RECT_F r = Button(kReceive);
        pen.Text(who, {x, r.top, x + w1 + 2 * s, r.bottom}, 12.5f * s, faint(0.6f));
        pen.Text(when, {x + w1, r.top, x + w1 + w2 + 4 * s, r.bottom}, 12.5f * s, faint(m_hot == kReceive ? 1.0f : 0.88f));
        const float ax = x + w1 + w2 + 10 * s, ay = (r.top + r.bottom) / 2 + 0.5f * s;
        pen.Path({{ax - 3 * s, ay - 1.5f * s}, {ax, ay + 1.6f * s}, {ax + 3 * s, ay - 1.5f * s}}, false, faint(0.6f), 1.4f * s);
    }

    void Send(const std::string& device) {
        const auto sent = m_sent.find(device);
        if (sent != m_sent.end() && !sent->second.Over()) {
            return;
        }
        if (host->hub.Offer(device, m_chosen.files, m_chosen.thumb)) {
            m_chosen.device.clear();
        }
    }
    void Press(int what) {
        switch (what) {
            case kClose: Close(); return;
            case kPick: chooser->Ask(); break;
            case kClear: m_chosen = {}; break;
            case kShowCode: m_code = !m_code; break;
            case kAllow: host->Allow(); break;
            case kSkip: host->WithoutAsking(); break;
            case kReceive: {
                MenuEntries menu;
                for (int i = 0; i < 2; i++) {
                    MenuEntry e;
                    e.text = i ? T(L"Zawsze od zeskanowanych telefonów") : T(L"Tylko gdy to okno jest otwarte");
                    e.checked = (g_settings.airdrop != 0) == (i != 0);
                    e.action = [this, i] {
                        g_settings.airdrop = i;
                        g_settings.Save();
                        Changed();
                    };
                    menu.push_back(e);
                }
                menu.push_back(MenuEntry::Line());
                MenuEntry forget;
                forget.text = T(L"Zapomnij wszystkie telefony");
                forget.action = [this] { host->Forget(); };
                menu.push_back(forget);
                const D2D_RECT_F r = Button(kReceive);
                POINT at{(LONG)((r.left + r.right) / 2 - 110 * m_scale), (LONG)r.bottom};
                ClientToScreen(m_window, &at);
                openMenu(std::move(menu), at);
                break;
            }
            default:
                if (what >= kDevices && what - kDevices < (int)m_devices.size()) {
                    const std::string id = m_devices[what - kDevices].id;
                    m_chosen.files.empty() ? chooser->Ask(id) : Send(id);
                }
        }
        Changed();
    }

    void Down(float x, float y) override {
        m_down = At(x, y);
        // By anything else it's moved, like a window.
        m_pulls = m_down == kNone && In(Inside(), x, y);
        GetCursorPos(&m_from);
        Repaint();
    }
    void Move(float x, float y, bool pressed) override {
        if (pressed && m_pulls) {
            POINT now;
            GetCursorPos(&now);
            Shift(now.x - m_from.x, now.y - m_from.y);
            m_from = now;
            return;
        }
        if (const int hot = At(x, y); hot != m_hot) {
            m_hot = hot;
            Repaint();
        }
    }
    void Up(float x, float y) override {
        const int down = std::exchange(m_down, kNone);
        m_pulls = false;
        Repaint();
        if (down != kNone && At(x, y) == down) {
            Press(down);
        }
    }

    RECT m_screen{};
    airdrop::DropFiles m_drop;
    airdrop::Chosen m_chosen;
    std::wstring m_problem;
    airdrop::Host::State m_state = airdrop::Host::kOff;
    std::vector<airdrop::Device> m_devices;
    std::map<std::string, airdrop::Transfer> m_sent;
    std::string m_link;
    airdrop::Qr m_qr;
    float m_devicesAt = 0, m_codeAt = 0, m_filesAt = 0;
    int m_hot = kNone, m_down = kNone, m_dropOn = kNone;
    bool m_shows = true, m_code = false, m_over = false, m_pulls = false;
    POINT m_from{};
};

// At the top right, below the menu bar: how far it is, and the question when the island isn't there.
class AirDropCard : public Panel {
   public:
    std::function<void(int id, bool yes)> onAnswer;
    std::function<void(int id)> onStop;
    std::function<void(const airdrop::Transfer&)> onShow;

    int Id() const { return IsOpen() ? m_t.id : 0; }
    void Set(const airdrop::Transfer& t, const RECT& screen, float top, float scale) {
        const bool same = IsOpen() && m_t.id == t.id && m_t.state == t.state;
        if (same && m_t.done == t.done && m_t.SecondsLeft() == t.SecondsLeft()) {
            return;
        }
        m_t = t;
        const float s = scale, height = (t.state == airdrop::Transfer::kAsking ? 134 : t.Over() ? 84 : 122) * s;
        if (!IsOpen()) {
            m_hot = m_down = -1;
            Show(screen.right - 400 * s - 14 * s, top, 400 * s, height, 134 * s, s, nullptr, false);
        } else if (!same) {
            m_hot = m_down = -1;
        }
        Grow(height);
        Repaint();
    }

   private:
    bool KeepsOpen() const override { return true; }
    bool OnGlass(float, float) const override { return true; }
    float Radius() const override { return 24; }
    void Hidden() override { m_t = {}; }

    int Buttons() const { return m_t.state == airdrop::Transfer::kAsking ? 2 : m_t.state == airdrop::Transfer::kGoing || (m_t.state == airdrop::Transfer::kDone && m_t.in) ? 1 : 0; }
    D2D_RECT_F Button(int i) const {
        const float s = m_scale;
        const D2D_RECT_F in = Inside();
        if (m_t.state == airdrop::Transfer::kAsking) {
            const float half = (in.right - in.left - 40 * s) / 2, x = in.left + 16 * s + i * (half + 8 * s);
            return {x, in.top + 86 * s, x + half, in.top + 120 * s};
        }
        const float w = Ui::Width(Name(i), 13 * s) + 28 * s, y = in.top + (m_t.state == airdrop::Transfer::kGoing ? 94 : 42) * s;
        return {in.right - 14 * s - w, y - 14 * s, in.right - 14 * s, y + 14 * s};
    }
    PCWSTR Name(int i) const { return m_t.state == airdrop::Transfer::kAsking ? i ? T(L"Przyjmij") : T(L"Odrzuć") : m_t.state == airdrop::Transfer::kGoing ? T(L"Anuluj") : T(L"Pokaż"); }

    void Paint(Pen& pen, Color ink, bool dark) override {
        using airdrop::Transfer;
        if (m_t.files.empty()) {
            return;
        }
        const float s = m_scale;
        const D2D_RECT_F in = Inside();
        auto faint = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };
        const bool asks = m_t.state == Transfer::kAsking, over = m_t.Over();
        const float size = (asks ? 58 : 52) * s;
        const D2D_RECT_F picture = asks ? D2D_RECT_F{in.left + 16 * s, in.top + 15 * s, in.left + 16 * s + size, in.top + 15 * s + size} : D2D_RECT_F{in.right - 16 * s - size, in.top + 16 * s, in.right - 16 * s, in.top + 16 * s + size};
        const bool pictured = m_t.thumb && !over;
        if (pictured) {
            airdrop::Paint(pen, *m_t.thumb, picture, 12 * s);
        }
        float left = in.left + 16 * s, right = in.right - 16 * s;
        if (asks && pictured) {
            left = picture.right + 14 * s;
        } else {
            // The phone, through a browser.
            const float x = in.left + 37 * s, y = in.top + (over ? 42 : 40) * s, r = 11 * s;
            const Color line = faint(0.92f);
            pen.Dot(x, y, 20 * s, faint(dark ? 0.24f : 0.16f));
            pen.Arc(x, y, r, 0, 2 * glyphs::kPi, line, 1.4f * s);
            pen.Line(x - r, y, x + r, y, line, 1.3f * s), pen.Line(x, y - r, x, y + r, line, 1.3f * s);
            const D2D1_ELLIPSE inner{{x, y}, r * 0.48f, r};
            pen.t->DrawEllipse(&inner, pen.Ink(line), 1.3f * s);
            const float bx = x + 14 * s, by = y + 14 * s;
            pen.Fill({bx - 9 * s, by - 9 * s, bx + 9 * s, by + 9 * s}, 5.5f * s, {0.04f, 0.48f, 1.0f});
            const float way = m_t.in ? 1.0f : -1.0f;
            pen.Line(bx, by - 4.5f * s, bx, by + 4.5f * s, {1, 1, 1}, 1.6f * s);
            pen.Path({{bx - 3.4f * s, by + way * 1.2f * s}, {bx, by + way * 4.5f * s}, {bx + 3.4f * s, by + way * 1.2f * s}}, false, {1, 1, 1}, 1.6f * s);
            left = x + 34 * s;
            right = over ? (Buttons() ? Button(0).left : in.right) - 12 * s : pictured ? picture.left - 10 * s : right;
        }
        const float top = in.top;
        if (asks) {
            pen.Text(airdrop::Title(m_t), {left, top + 20 * s, right, top + 44 * s}, 15.5f * s, ink, true);
            pen.Text(airdrop::About(m_t.files), {left, top + 44 * s, right, top + 65 * s}, 13 * s, faint(0.66f));
        } else if (over) {
            std::wstring title, text = m_t.why.empty() ? airdrop::About(m_t.files) : m_t.why;
            switch (m_t.state) {
                case Transfer::kDone:
                    title = m_t.in ? T(L"Zapisano w Pobranych") : T(L"Wysłano");
                    if (!m_t.in) text = m_t.with + L", " + airdrop::Amount(m_t.files);
                    break;
                case Transfer::kStopped: title = m_t.in ? T(L"Odbieranie anulowane") : T(L"Wysyłanie anulowane"); break;
                case Transfer::kDeclined: title = m_t.with, text = T(L"Odrzucono"); break;
                default: title = m_t.in ? T(L"Nie udało się odebrać") : T(L"Nie udało się wysłać"); break;
            }
            pen.Text(title, {left, top + 21 * s, right, top + 43 * s}, 14.5f * s, ink, true);
            pen.Text(text, {left, top + 42 * s, right, top + 62 * s}, 12.5f * s, faint(0.66f));
        } else {
            pen.Text(m_t.in ? T(L"Odbieranie") : T(L"Wysyłanie"), {left, top + 13 * s, right, top + 31 * s}, 12.5f * s, faint(0.72f), true);
            const float w = std::min(Ui::Width(m_t.with, 14.5f * s, true) + 2 * s, right - left);
            pen.Text(m_t.with, {left, top + 30 * s, left + w, top + 51 * s}, 14.5f * s, ink, true);
            pen.Text(std::wstring(L" · ") + T(L"przeglądarka"), {left + w, top + 30 * s, right, top + 51 * s}, 13.5f * s, faint(0.80f));
            pen.Text(airdrop::Amount(m_t.files) + L" · " + files::FormatSize(m_t.total), {left, top + 50 * s, right, top + 70 * s}, 13.5f * s, faint(0.90f));
            const D2D_RECT_F stop = Button(0);
            const std::wstring note = airdrop::Progress(m_t);
            const float room = Ui::Width(L"100% · 59 min", 12.5f * s), y = top + 94 * s, from = in.left + 16 * s, to = stop.left - room - 22 * s;
            pen.Fill({from, y - 2.5f * s, to, y + 2.5f * s}, 2.5f * s, faint(0.18f));
            pen.Fill({from, y - 2.5f * s, from + std::max(5 * s, (to - from) * m_t.Part()), y + 2.5f * s}, 2.5f * s, theme::Now().vivid);
            pen.Text(note, {to + 8 * s, y - 10 * s, stop.left - 10 * s, y + 10 * s}, 12.5f * s, faint(0.86f), false, Ui::Right);
        }
        for (int i = 0; i < Buttons(); i++) {
            const D2D_RECT_F r = Button(i);
            const bool strong = asks && i == 1;
            const float more = m_down == i ? 0.08f : m_hot == i ? 0.05f : 0;
            pen.Fill(r, (r.bottom - r.top) / 2, strong ? theme::With(theme::Accent(), 0.92f + more) : faint((dark ? 0.17f : 0.10f) + more));
            pen.Text(Name(i), r, 13 * s, strong ? Color{1, 1, 1} : ink, asks, Ui::Center);
        }
    }
    int At(float x, float y) const {
        for (int i = 0; i < Buttons(); i++) {
            if (In(Button(i), x, y)) {
                return i;
            }
        }
        return -1;
    }
    void Down(float x, float y) override { m_down = At(x, y), Repaint(); }
    void Move(float x, float y, bool) override {
        if (const int hot = At(x, y); hot != m_hot) {
            m_hot = hot;
            Repaint();
        }
    }
    void Up(float x, float y) override {
        const int down = std::exchange(m_down, -1);
        Repaint();
        if (down < 0 || At(x, y) != down) {
            return;
        }
        const airdrop::Transfer t = m_t;
        if (t.state == airdrop::Transfer::kAsking) {
            onAnswer(t.id, down == 1);
        } else if (t.state == airdrop::Transfer::kGoing) {
            onStop(t.id);
        } else {
            onShow(t);
        }
    }

    airdrop::Transfer m_t;
    int m_hot = -1, m_down = -1;
};

// All of it together, for the shell.
class AirDrop {
   public:
    AirDropPanel panel;
    AirDropCard card;
    std::function<void(const std::wstring& path)> show;  // In our files.
    // The question, on the island. Without them, or while it isn't shown, on the card.
    std::function<bool()> islandShown;
    std::function<void(IslandCard)> setIsland;
    std::function<void(const std::wstring& id)> removeIsland;

    bool Create() {
        if (!panel.Create(L"FurtherisAirDrop") || !card.Create(L"FurtherisTransfer")) {
            return false;
        }
        // An answer on the card doesn't take the keyboard from what's being written.
        SetWindowLongPtrW(card.Window(), GWL_EXSTYLE, GetWindowLongPtrW(card.Window(), GWL_EXSTYLE) | WS_EX_NOACTIVATE);
        panel.host = &m_host, panel.chooser = &m_chooser;
        panel.Start();
        card.onAnswer = [this](int id, bool yes) { m_host.hub.Answer(id, yes); };
        card.onStop = [this](int id) { m_host.hub.Stop(id); };
        card.onShow = [this](const airdrop::Transfer& t) { Shown(t); };
        return true;
    }
    void Start() {
        std::thread(airdrop::CleanPacked).detach();
        // For the home screen of the phone.
        m_host.Start(airdrop::DownloadsFolder(), Png(own::DrawIcon(own::kAirDrop)), g_testDraw);
        m_runs = true;
    }
    void Stop() { m_host.Stop(); }
    void Destroy() { panel.Destroy(), card.Destroy(); }
    void Lost() { panel.Lost(), card.Lost(); }
    bool Ours(HWND window) const { return window && (window == panel.Window() || window == card.Window()); }

    void Open(std::vector<std::wstring> paths, const RECT& screen, float scale, HWND back) {
        m_host.Want(true, g_settings.airdrop != 0);
        panel.Open(screen, scale, back);
        if (!paths.empty()) {
            m_chooser.Take(std::move(paths));
            panel.Changed();
        }
    }

    // For every frame. Only looks closer when something has changed.
    void Look(const RECT& screen, float top, float scale) {
        if (!m_runs) {
            return;
        }
        using airdrop::Transfer;
        const double now = Seconds();
        // While a dialog is open for choosing files, the window may be behind it.
        m_host.Want(panel.IsOpen() || m_chooser.Works(), g_settings.airdrop != 0);
        if (airdrop::Chosen chosen; m_chooser.Done(chosen)) {
            panel.Set(std::move(chosen));
        }
        const unsigned serial = m_host.hub.Serial();
        const auto state = m_host.Now();
        const bool works = m_chooser.Works(), island = islandShown && islandShown();
        // A bit slower than the files come, or it would be drawn all the time.
        if ((serial == m_serial && state == m_state && works == m_worked && island == m_island && now < m_until) || now < m_lookAt) {
            return;
        }
        m_lookAt = now + 0.1;
        m_serial = serial, m_state = state, m_worked = works, m_island = island;
        panel.Changed();

        const std::vector<Transfer> all = m_host.hub.Transfers();
        const Transfer *asks = nullptr, *goes = nullptr, *over = nullptr;
        m_until = 1e18;
        for (auto& t : all) {
            if (t.state == Transfer::kAsking && t.in && !asks) {
                asks = &t;
            } else if (t.state == Transfer::kGoing && (t.in || !panel.IsOpen())) {
                goes = goes && goes->in ? goes : &t;
            } else if (t.Over() && !m_gone.contains(t.id) && t.state != Transfer::kDeclined && (t.in || !panel.IsOpen())) {
                const double until = t.ended + (t.state == Transfer::kDone ? 8 : 5);
                if (now < until) {
                    over = &t;
                    m_until = std::min(m_until, until);
                }
            }
        }
        std::erase_if(m_gone, [&](int id) { return std::none_of(all.begin(), all.end(), [&](auto& t) { return t.id == id; }); });
        if (asks && asks->id != m_rang) {
            m_rang = asks->id;
            if (!g_testDraw) {
                chime::Play(chime::kSoftBell);
            }
        }
        // On the island there's room for the question, and next to it for what still goes.
        const int question = asks && island && setIsland ? asks->id : 0;
        if (question != m_question) {
            if (m_question) {
                removeIsland(kCard);
            }
            m_question = question;
            if (question) {
                setIsland(Question(*asks));
            }
        }
        const Transfer* seen = asks && !question ? asks : goes ? goes : over;
        if (seen) {
            card.Set(*seen, screen, top, scale);
        } else if (card.IsOpen()) {
            card.Close(false);
        }
    }

   private:
    static constexpr PCWSTR kCard = L"airdrop";

    IslandCard Question(const airdrop::Transfer& t) {
        IslandCard one;
        one.id = kCard, one.rank = IslandCard::kQuestion;
        one.title = airdrop::Title(t), one.text = airdrop::About(t.files);
        one.buttons = {{T(L"Odrzuć"), false}, {T(L"Przyjmij"), true}};
        if (t.thumb) {
            one.picture = std::make_shared<IconImage>();
            one.picture->size = airdrop::kThumb, one.picture->pixels = *t.thumb, one.picture->fullBleed = true;
        } else {
            one.picture = OwnIcon(own::kAirDrop);
        }
        one.onButton = [this, id = t.id](int button) { m_host.hub.Answer(id, button == 1); };
        one.onClose = [this, id = t.id] { m_host.hub.Answer(id, false); };
        return one;
    }
    void Shown(const airdrop::Transfer& t) {
        m_gone.insert(t.id);
        m_until = 0;
        if (show && !t.files.empty() && !t.files.back().path.empty()) {
            show(t.files.back().path);
        }
    }
    static std::string Png(std::vector<uint32_t> pixels) {
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        ComPtr<IStream> out;
        ComPtr<IWICBitmap> bitmap;
        std::string png;
        if (pixels.size() != 256 * 256 || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) || FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &out)) ||
            FAILED(wic->CreateBitmapFromMemory(256, 256, GUID_WICPixelFormat32bppPBGRA, 256 * 4, 256 * 256 * 4, (BYTE*)pixels.data(), &bitmap)) || FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
            FAILED(encoder->Initialize(out.Get(), WICBitmapEncoderNoCache)) || FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) ||
            FAILED(frame->WriteSource(bitmap.Get(), nullptr)) || FAILED(frame->Commit()) || FAILED(encoder->Commit())) {
            return png;
        }
        HGLOBAL memory = nullptr;
        STATSTG about{};
        if (SUCCEEDED(out->Stat(&about, STATFLAG_NONAME)) && SUCCEEDED(GetHGlobalFromStream(out.Get(), &memory))) {
            if (const void* data = GlobalLock(memory)) {
                png.assign((const char*)data, (size_t)about.cbSize.QuadPart);
                GlobalUnlock(memory);
            }
        }
        return png;
    }

    airdrop::Host m_host;
    airdrop::Chooser m_chooser;
    airdrop::Host::State m_state = airdrop::Host::kOff;
    std::set<int> m_gone;
    unsigned m_serial = 0;
    int m_question = 0, m_rang = 0;
    double m_until = 0, m_lookAt = 0;
    bool m_runs = false, m_worked = false, m_island = false;
};
