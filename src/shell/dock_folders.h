// Folders in the dock, next to the bin. A click shows what's in them, the newest
// first, and any of it can be opened or dragged away.
#pragma once
#include <shlobj.h>

#include "../core/away.h"
#include "apps.h"
#include "panel.h"
#include "window_shapes.h"

namespace dock_folders {

inline std::wstring File() { return DataFolder() + L"\\folders.txt"; }

inline std::wstring Downloads() {
    PWSTR path = nullptr;
    std::wstring found = SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &path)) ? path : L"";
    CoTaskMemFree(path);
    return found;
}

// Downloads, until something else is chosen.
inline std::vector<std::wstring> Load() {
    if (GetFileAttributesW(File().c_str()) == INVALID_FILE_ATTRIBUTES) {
        const std::wstring path = Downloads();
        return path.empty() ? std::vector<std::wstring>{} : std::vector{path};
    }
    std::vector<std::wstring> all;
    const std::wstring text = Wide(ReadFileText(File()));
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(L'\n', at), text.size());
        std::wstring line = text.substr(at, end - at);
        std::erase(line, L'\r');
        if (!line.empty() && all.size() < 6) {
            all.push_back(line);
        }
        at = end + 1;
    }
    return all;
}
inline void Save(const std::vector<std::wstring>& all) {
    std::wstring text;
    for (auto& path : all) {
        text += path + L"\n";
    }
    WriteFileText(File(), Utf8(text), false);
}
inline bool Has(const std::wstring& path) {
    const auto all = Load();
    return std::any_of(all.begin(), all.end(), [&](auto& one) { return _wcsicmp(one.c_str(), path.c_str()) == 0; });
}
inline void Add(const std::wstring& path) {
    if (!Has(path)) {
        auto all = Load();
        all.push_back(path);
        Save(all);
    }
}
inline void Remove(const std::wstring& path) {
    auto all = Load();
    std::erase_if(all, [&](auto& one) { return _wcsicmp(one.c_str(), path.c_str()) == 0; });
    Save(all);
}

inline std::wstring NameOfFolder(const std::wstring& path) {
    ComPtr<IShellItem> item;
    SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item));
    const std::wstring name = NameOf(item.Get());
    return name.empty() ? path.substr(path.find_last_of(L'\\') + 1) : name;
}

// A folder of glass, with an arrow for what was downloaded.
inline std::shared_ptr<IconImage> Icon(const std::wstring& path) {
    static std::map<bool, std::shared_ptr<IconImage>> made;
    const bool down = _wcsicmp(path.c_str(), Downloads().c_str()) == 0;
    std::shared_ptr<IconImage>& icon = made[down];
    if (icon) {
        return icon;
    }
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<ID2D1RenderTarget> target;
    D2D1_RENDER_TARGET_PROPERTIES props{};
    props.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
    props.dpiX = props.dpiY = 96;
    if (!Ui::D2d() || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
        FAILED(wic->CreateBitmap(256, 256, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap)) || FAILED(Ui::D2d()->CreateWicBitmapRenderTarget(bitmap.Get(), &props, &target))) {
        return nullptr;
    }
    target->BeginDraw();
    {
        Pen pen(target.Get());
        own::Background(pen, {1.0f, 0.985f, 0.985f}, {0.95f, 0.84f, 0.86f});
        const Color back{0.74f, 0.20f, 0.33f}, front{0.95f, 0.47f, 0.55f};
        pen.Fill({48, 62, 128, 120}, 16, back);
        pen.Fill({48, 80, 208, 194}, 20, back);
        pen.Fill({48, 100, 208, 198}, 20, front);
        if (down) {
            pen.Line(128, 120, 128, 172, {1, 1, 1}, 14);
            pen.Path({{106, 152}, {128, 174}, {150, 152}}, false, {1, 1, 1}, 14);
        }
    }
    std::vector<uint32_t> pixels(256 * 256);
    if (SUCCEEDED(target->EndDraw()) && SUCCEEDED(bitmap->CopyPixels(nullptr, 256 * 4, 256 * 256 * 4, (BYTE*)pixels.data()))) {
        icon = PrepareIcon(256, 256, std::move(pixels));
    }
    return icon;
}

}  // namespace dock_folders

class FolderPanel : public Panel {
   public:
    std::function<void(const std::wstring& path, bool folder)> openFile;
    std::function<void(MenuEntries, POINT)> openMenu;
    std::function<bool()> menuOpen;
    std::function<void(const std::wstring& path)> drag;

    bool dragging = false;

    const std::wstring& Path() const { return m_path; }

    // `at` is where it grows from: above the dock, or next to it.
    void Open(const std::wstring& path, POINT at, DockSide side, const RECT& screen, float scale, HWND back) {
        m_path = path, m_name = dock_folders::NameOfFolder(path);
        m_hot = m_down = kNone;
        m_scroll = 0;
        m_items.clear();
        const float w = kWidth * scale, h = kHeight * scale, edge = 10 * scale;
        float x = at.x - w / 2, y = at.y - h;
        if (side != DockSide::kBottom) {
            x = side == DockSide::kLeft ? (float)at.x : at.x - w, y = at.y - h / 2;
        }
        x = std::clamp(x, screen.left + edge, std::max(screen.left + edge, screen.right - w - edge));
        y = std::clamp(y, screen.top + edge, std::max(screen.top + edge, screen.bottom - h - edge));
        Show(x, y, w, h, h, scale, back);
        Load((int)std::lround(64 * scale));
    }

   protected:
    bool KeepsOpen() const override { return dragging || (menuOpen && menuOpen()); }
    void Hidden() override {
        std::lock_guard lock(m_shared->mutex);
        m_shared->serial++;  // What still loads isn't wanted any more.
        m_shared->items.clear();
        m_items.clear();
    }
    void Tick() override {
        std::unique_lock lock(m_shared->mutex);
        if (std::exchange(m_shared->old, false) && !m_path.empty()) {
            lock.unlock();
            Load((int)std::lround(64 * m_scale));
            return;
        }
        if (m_shared->changed) {
            m_shared->changed = false;
            m_items = m_shared->items;
            m_loaded = m_shared->done;
            Repaint();
        }
    }
    void Paint(Pen& pen, Color ink, bool) override {
        const D2D_RECT_F in = Inside();
        const float s = m_scale;
        auto tone = [&](float a) { return Color{ink.r, ink.g, ink.b, a}; };
        const D2D_RECT_F body{in.left, in.top + kTop * s, in.right, in.bottom - 6 * s};
        pen.t->PushAxisAlignedClip(&body, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        for (int i = 0; i < (int)m_items.size(); i++) {
            const D2D_RECT_F r = Cell(i);
            if (r.bottom < body.top || r.top > body.bottom) {
                continue;
            }
            const Item& item = m_items[i];
            if (i == m_hot || i == m_down) {
                pen.Fill({r.left + 3 * s, r.top, r.right - 3 * s, r.bottom}, 12 * s, tone(i == m_down ? 0.17f : 0.10f));
            }
            const float x = (r.left + r.right) / 2, y = r.top + 40 * s;
            if (item.picture && item.picture->width) {
                const float k = std::min({64 * s / item.picture->width, 64 * s / item.picture->height, 1.0f}), w = item.picture->width * k / 2, h = item.picture->height * k / 2;
                Picture(pen, *item.picture, {x - w, y - h, x + w, y + h});
            } else {
                pen.Stroke({x - 20 * s, y - 25 * s, x + 20 * s, y + 25 * s}, 5 * s, tone(0.25f), 1.5f * s);
            }
            pen.Text(item.name, {r.left + 7 * s, r.top + 74 * s, r.right - 7 * s, r.top + 92 * s}, 12 * s, tone(0.93f), false, Ui::Center);
        }
        pen.t->PopAxisAlignedClip();
        pen.Text(m_name, {in.left + 20 * s, in.top + 12 * s, in.right - 150 * s, in.top + 42 * s}, 16 * s, tone(0.95f), true);
        const D2D_RECT_F all = Button();
        pen.Fill(all, 13 * s, tone(m_down == kAll ? 0.22f : m_hot == kAll ? 0.16f : 0.10f));
        pen.Text(T(L"Otwórz w Plikach"), {all.left, all.top, all.right, all.bottom - s}, 12.5f * s, tone(0.92f), true, Ui::Center);
        if (m_items.empty() && m_loaded) {
            pen.Text(T(L"Ten folder jest pusty"), {in.left, in.top, in.right, in.bottom}, 14 * s, tone(0.50f), false, Ui::Center);
        }
        if (Most() > 0) {
            const float room = body.bottom - body.top - 8 * s, size = std::max(24 * s, room * room / (room + Most())), y = body.top + 4 * s + (room - size) * m_scroll / Most();
            pen.Fill({in.right - 9 * s, y, in.right - 5 * s, y + size}, 2 * s, tone(0.28f));
        }
    }

    void Down(float x, float y) override {
        m_down = At(x, y);
        m_from = {x, y};
        Repaint();
    }
    void Move(float x, float y, bool pressed) override {
        if (pressed && m_down >= 0 && m_down < (int)m_items.size() && std::hypot(x - m_from.x, y - m_from.y) > 8 * m_scale) {
            const std::wstring path = m_items[m_down].path;
            m_down = kNone;
            ReleaseCapture();
            if (drag) {
                drag(path);
            }
            return;
        }
        const int hot = At(x, y);
        if (hot != m_hot) {
            m_hot = hot;
            Repaint();
        }
    }
    void Up(float x, float y) override {
        const int at = At(x, y), down = std::exchange(m_down, (int)kNone);
        Repaint();
        if (at != down || at == kNone) {
            return;
        }
        const std::wstring path = at == kAll ? m_path : m_items[at].path;
        const bool folder = at == kAll || m_items[at].folder;
        Close(false);
        openFile(path, folder);
    }
    void Menu(float x, float y) override {
        const int at = At(x, y);
        if (at < 0) {
            return;
        }
        const Item item = m_items[at];
        MenuEntries entries;
        auto entry = [&](PCWSTR text, std::function<void()> action) {
            MenuEntry e;
            e.text = text, e.action = std::move(action);
            entries.push_back(std::move(e));
        };
        entry(T(L"Otwórz"), [this, item] {
            Close(false);
            openFile(item.path, item.folder);
        });
        entry(T(L"Pokaż w Plikach"), [this, item] {
            Close(false);
            openFile(L"/select " + item.path, true);
        });
        entries.push_back(MenuEntry::Line());
        entry(T(L"Przenieś do kosza"), [shared = m_shared, item] {
            away::Do([shared, item] {
                std::wstring from = item.path + L'\0';
                SHFILEOPSTRUCTW what{};
                what.wFunc = FO_DELETE;
                what.pFrom = from.c_str();
                what.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING | FOF_SILENT;
                SHFileOperationW(&what);
                std::lock_guard lock(shared->mutex);
                shared->old = true;
            });
        });
        const POINT o = Origin();
        openMenu(std::move(entries), {o.x + (LONG)x, o.y + (LONG)y});
    }
    void Wheel(float, float, float steps) override {
        m_scroll = std::clamp(m_scroll - steps * 60 * m_scale, 0.0f, Most());
        Repaint();
    }

   private:
    static constexpr float kWidth = 536, kHeight = 386, kTop = 54, kCell = 100;
    static constexpr int kColumns = 5, kMostItems = 60;
    enum { kNone = -1, kAll = -2 };
    struct Image {
        UINT width = 0, height = 0;
        std::vector<uint32_t> pixels;
    };
    struct Item {
        std::wstring path, name;
        bool folder = false;
        long long changed = 0;
        std::shared_ptr<Image> picture;
    };
    struct Shared {
        std::mutex mutex;
        std::vector<Item> items;
        unsigned serial = 0;
        bool changed = false, done = false, old = false;
    };

    D2D_RECT_F Button() const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale;
        return {in.right - 146 * s, in.top + 14 * s, in.right - 16 * s, in.top + 40 * s};
    }
    D2D_RECT_F Cell(int i) const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, x = in.left + (14 + i % kColumns * 101.6f) * s, y = in.top + (kTop + i / kColumns * (kCell + 4)) * s - m_scroll;
        return {x, y, x + 101.6f * s, y + kCell * s};
    }
    float Most() const { return std::max(0.0f, ((((int)m_items.size() + kColumns - 1) / kColumns) * (kCell + 4) - (kHeight - kTop - 8)) * m_scale); }
    int At(float x, float y) const {
        if (In(Button(), x, y)) {
            return kAll;
        }
        if (y > Inside().top + kTop * m_scale) {
            for (int i = 0; i < (int)m_items.size(); i++) {
                if (In(Cell(i), x, y)) {
                    return i;
                }
            }
        }
        return kNone;
    }
    static void Picture(Pen& pen, const Image& image, const D2D_RECT_F& r) {
        ComPtr<ID2D1Bitmap> bitmap;
        D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
        if (SUCCEEDED(pen.t->CreateBitmap({image.width, image.height}, image.pixels.data(), image.width * 4, &props, &bitmap))) {
            pen.t->DrawBitmap(bitmap.Get(), &r, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
        }
    }
    static std::shared_ptr<Image> PictureOf(IShellItem* item, int size) {
        ComPtr<IShellItemImageFactory> factory;
        HBITMAP bitmap = nullptr;
        auto image = std::make_shared<Image>();
        if (!item || FAILED(item->QueryInterface(IID_PPV_ARGS(&factory))) || FAILED(factory->GetImage({size, size}, SIIGBF_RESIZETOFIT, &bitmap))) {
            return image;
        }
        BITMAP bm{};
        GetObjectW(bitmap, sizeof(bm), &bm);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), bm.bmWidth, -bm.bmHeight, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        image->pixels.resize((size_t)bm.bmWidth * bm.bmHeight);
        HDC dc = GetDC(nullptr);
        if (bm.bmWidth > 0 && GetDIBits(dc, bitmap, 0, bm.bmHeight, image->pixels.data(), &info, DIB_RGB_COLORS)) {
            image->width = bm.bmWidth, image->height = bm.bmHeight;
            // Photos have no alpha, and then all of it is there.
            if (std::none_of(image->pixels.begin(), image->pixels.end(), [](uint32_t p) { return p >> 24; })) {
                for (uint32_t& p : image->pixels) {
                    p |= 0xFF000000;
                }
            }
        }
        ReleaseDC(nullptr, dc);
        DeleteObject(bitmap);
        return image;
    }

    void Load(int size) {
        unsigned serial;
        {
            std::lock_guard lock(m_shared->mutex);
            serial = ++m_shared->serial;
            m_shared->done = false;
        }
        m_loaded = false;
        std::thread([shared = m_shared, serial, size, path = m_path] {
            std::vector<Item> items;
            WIN32_FIND_DATAW found;
            HANDLE search = FindFirstFileW((path + L"\\*").c_str(), &found);
            for (BOOL more = search != INVALID_HANDLE_VALUE; more; more = FindNextFileW(search, &found)) {
                if (!(found.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) && wcscmp(found.cFileName, L".") != 0 && wcscmp(found.cFileName, L"..") != 0) {
                    const FILETIME& t = std::max(found.ftCreationTime, found.ftLastWriteTime, [](auto& a, auto& b) { return CompareFileTime(&a, &b) < 0; });
                    items.push_back({path + L"\\" + found.cFileName, found.cFileName, (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, (long long)t.dwHighDateTime << 32 | t.dwLowDateTime, nullptr});
                }
            }
            if (search != INVALID_HANDLE_VALUE) {
                FindClose(search);
            }
            std::sort(items.begin(), items.end(), [](auto& a, auto& b) { return a.changed > b.changed; });
            items.resize(std::min<size_t>(items.size(), kMostItems));
            auto give = [&](bool done) {
                std::lock_guard lock(shared->mutex);
                if (shared->serial != serial) {
                    return false;
                }
                shared->items = items, shared->changed = true, shared->done = done;
                return true;
            };
            if (!give(items.empty())) {
                return;
            }
            const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            for (size_t i = 0; i < items.size(); i++) {
                ComPtr<IShellItem> item;
                SHCreateItemFromParsingName(items[i].path.c_str(), nullptr, IID_PPV_ARGS(&item));
                items[i].picture = PictureOf(item.Get(), size);
                if ((i % 5 == 4 || i + 1 == items.size()) && !give(i + 1 == items.size())) {
                    break;
                }
            }
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
        }).detach();
    }

    std::shared_ptr<Shared> m_shared = std::make_shared<Shared>();
    std::vector<Item> m_items;
    std::wstring m_path, m_name;
    V2 m_from{};
    int m_hot = kNone, m_down = kNone;
    float m_scroll = 0;
    bool m_loaded = false;
};
