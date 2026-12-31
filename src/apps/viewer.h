// Pictures and PDFs. With Space on the desktop, a quick look at any file.
#pragma once
#include <propkey.h>
#include <shobjidl.h>

#include "encoding.h"
#include "file_glyphs.h"
#include "pdf.h"
#include "thumbs.h"
#include "ui_app.h"

class ViewerApp : public UiApp {
   public:
    // `quick`: it closes with Space again, or when another window is used.
    bool Start(const std::wstring& path, bool quick = false) {
        m_quick = quick;
        const V2 size = FirstSize(path);
        if (!Create(L"FurtherisViewer", T(L"Podgląd"), size.x, size.y, L"Furtheris.Viewer")) {
            return false;
        }
        Begin();
        m_password.placeholder = T(L"Hasło do pliku");
        m_thumbs.Start(m_window, kThumbs);
        m_work = std::make_shared<Work>();
        m_work->window = m_window;
        std::thread(Run, m_work).detach();
        Go(path);
        return true;
    }
    ~ViewerApp() override {
        if (m_work) {
            std::lock_guard lock(m_work->mutex);
            m_work->quit = true;
            m_work->wake.notify_all();
        }
    }
    bool IsQuick() const { return m_quick; }
    void CloseSoon() { PostMessageW(m_window, WM_CLOSE, 0, 0); }
    static bool IsPicture(const std::wstring& extension) { return Thumbs::IsImage(extension); }

   private:
    static constexpr UINT kThumbs = WM_APP + 1, kLoaded = WM_APP + 2;
    static constexpr UINT_PTR kSharper = 81;
    enum Id { kBefore = 1, kAfter, kLess, kMore, kTurn, kDots, kOpenButton, kList, kPasswordField, kPages = 100 };
    enum Kind { kNothing, kPicture, kPdf, kText, kOther };

    // ---- What loads, on a thread of its own ----

    struct Job {
        int serial = 0, page = -1;  // -1: the file itself.
        std::wstring path, password;
        Kind kind = kNothing;
        int size = 0;               // The longest side of a picture, or the width of a page.
        int turn = 0;
        bool small = false;         // For the list of pages.
    };
    struct Loaded {
        Job job;
        bool ok = false, locked = false;
        int width = 0, height = 0;  // Of the pixels.
        V2 whole{};                 // Of the picture itself.
        std::vector<uint32_t> pixels;
        std::vector<Pdf::Size> pages;
    };
    struct Work {
        std::mutex mutex;
        std::condition_variable wake;
        std::vector<Job> jobs;
        std::vector<Loaded> done;
        HWND window = nullptr;
        bool quit = false;
    };
    static void Run(std::shared_ptr<Work> work) {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        Modern::patience = 3000;
        {
            Pdf pdf;
            while (true) {
                Job job;
                {
                    std::unique_lock lock(work->mutex);
                    work->wake.wait(lock, [&] { return work->quit || !work->jobs.empty(); });
                    if (work->quit) {
                        break;
                    }
                    job = work->jobs.front();
                    work->jobs.erase(work->jobs.begin());
                }
                Loaded loaded;
                loaded.job = job;
                if (job.kind == kPdf && job.page < 0) {
                    loaded.ok = pdf.Open(job.path, job.password);
                    loaded.locked = pdf.locked || (!loaded.ok && !job.password.empty());
                    loaded.pages = pdf.sizes;
                } else if (job.kind == kPdf) {
                    loaded.ok = pdf.Draw(job.page, job.size, loaded.pixels, loaded.width, loaded.height);
                } else {
                    loaded.ok = Decode(job, loaded);
                }
                std::lock_guard lock(work->mutex);
                if (!work->quit) {
                    work->done.push_back(std::move(loaded));
                    PostMessageW(work->window, kLoaded, 0, 0);
                }
            }
        }
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
    }
    static bool Decode(const Job& job, Loaded& out) {
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICBitmapScaler> scaler;
        ComPtr<IWICFormatConverter> converter;
        ComPtr<IWICBitmapFlipRotator> turner;
        UINT w = 0, h = 0;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
            FAILED(wic->CreateDecoderFromFilename(job.path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) || FAILED(decoder->GetFrame(0, &frame)) ||
            FAILED(frame->GetSize(&w, &h)) || !w || !h) {
            return false;
        }
        // How the camera was held.
        int orientation = 1;
        ComPtr<IWICMetadataQueryReader> facts;
        PROPVARIANT value;
        PropVariantInit(&value);
        if (SUCCEEDED(frame->GetMetadataQueryReader(&facts)) && (SUCCEEDED(facts->GetMetadataByName(L"/app1/ifd/{ushort=274}", &value)) || SUCCEEDED(facts->GetMetadataByName(L"/ifd/{ushort=274}", &value))) &&
            value.vt == VT_UI2) {
            orientation = value.uiVal;
        }
        PropVariantClear(&value);
        const float k = std::min(1.0f, (float)job.size / std::max(w, h));
        const UINT sw = std::max(1u, (UINT)std::lround(w * k)), sh = std::max(1u, (UINT)std::lround(h * k));
        IWICBitmapSource* source = frame.Get();
        if (k < 1) {
            if (FAILED(wic->CreateBitmapScaler(&scaler)) || FAILED(scaler->Initialize(source, sw, sh, WICBitmapInterpolationModeFant))) {
                return false;
            }
            source = scaler.Get();
        }
        if (FAILED(wic->CreateFormatConverter(&converter)) || FAILED(converter->Initialize(source, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) {
            return false;
        }
        // Quarters to the right, and whether it's a mirror picture.
        static constexpr int quarters[] = {0, 0, 0, 2, 2, 3, 1, 1, 3};
        const bool mirror = orientation == 2 || orientation == 4 || orientation == 5 || orientation == 7;
        const int turn = ((orientation > 0 && orientation < 9 ? quarters[orientation] : 0) + job.turn) % 4;
        ComPtr<IWICBitmap> kept;
        const UINT ow = turn % 2 ? sh : sw, oh = turn % 2 ? sw : sh;
        // The turner asks for its source from side to side, so that has to be there already.
        if (FAILED(wic->CreateBitmapFromSource(converter.Get(), WICBitmapCacheOnLoad, &kept)) || FAILED(wic->CreateBitmapFlipRotator(&turner)) ||
            FAILED(turner->Initialize(kept.Get(), (WICBitmapTransformOptions)(turn | (mirror ? WICBitmapTransformFlipHorizontal : 0))))) {
            return false;
        }
        out.width = ow, out.height = oh;
        out.whole = turn % 2 ? V2{(float)h, (float)w} : V2{(float)w, (float)h};
        out.pixels.resize((size_t)ow * oh);
        return SUCCEEDED(turner->CopyPixels(nullptr, ow * 4, ow * oh * 4, (BYTE*)out.pixels.data()));
    }

    void Ask(Job job) {
        job.serial = m_serial;
        std::lock_guard lock(m_work->mutex);
        for (auto& other : m_work->jobs) {
            if (other.serial == job.serial && other.page == job.page && other.small == job.small) {
                other = job;
                return;
            }
        }
        m_work->jobs.push_back(std::move(job));
        m_work->wake.notify_all();
    }

    // ---- Files ----

    static Kind KindOf(const std::wstring& path) {
        FileEntry e;
        e.name = files::NameOf(path);
        const std::wstring extension = e.Extension();
        return PathIsDirectoryW(path.c_str()) ? kOther : IsPicture(extension) && extension != L"svg" ? kPicture : extension == L"pdf" ? kPdf : kNothing;
    }
    // As big as the picture, but not more than the screen has.
    static V2 FirstSize(const std::wstring& path) {
        const float s = GetDpiForSystem() / 96.0f;
        RECT work;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        const float mw = (work.right - work.left) / s * 0.8f, mh = (work.bottom - work.top) / s * 0.86f;
        const Kind kind = KindOf(path);
        if (kind == kPdf) {
            return {std::min(880.0f, mw), mh};
        }
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        UINT w = 0, h = 0;
        if (kind == kPicture && SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
            SUCCEEDED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) && SUCCEEDED(decoder->GetFrame(0, &frame)) &&
            SUCCEEDED(frame->GetSize(&w, &h)) && w && h) {
            const float k = std::min({1.0f, mw * s / w, (mh - 52) * s / h});
            return {std::max(520.0f, w * k / s), std::max(360.0f, h * k / s + 52)};
        }
        return {720, 520};
    }

    void Go(const std::wstring& path) {
        m_path = path;
        m_file = {};
        m_file.path = path, m_file.name = files::NameOf(path);
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) {
            m_file.folder = data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
            m_file.size = (ULONGLONG)data.nFileSizeHigh << 32 | data.nFileSizeLow;
            m_file.time = data.ftLastWriteTime;
        }
        m_serial++;
        {
            std::lock_guard lock(m_work->mutex);
            m_work->jobs.clear();
        }
        // The next PDF may ask for the same pages at the same width right away.
        m_pages.clear(), m_small.clear(), m_sizes.clear();
        m_asked.clear(), m_askedSmall.clear();
        m_picture = {};
        m_failed = m_locked = false;
        m_turn = 0;
        m_zoom = {1, 0}, m_zoomTo = 1;
        m_pan = {}, m_panTo = {};
        m_scroll = {}, m_scrollTo = 0;
        m_text.clear();
        Focus(nullptr);
        m_kind = path.empty() ? kNothing : KindOf(path);
        if (m_kind == kNothing && !path.empty()) {
            ReadText();
        }
        SetTitle(path.empty() ? T(L"Podgląd") : m_file.name);
        if (m_kind == kPicture) {
            Ask({.path = path, .kind = kPicture, .size = Needed()});
        } else if (m_kind == kPdf) {
            Ask({.path = path, .kind = kPdf});
        }
        FindOthers();
        Invalidate();
    }
    void ReadText() {
        m_kind = kOther;
        FileEntry& e = m_file;
        const DWORD attributes = GetFileAttributesW(e.path.c_str());
        // Reading a file that's only in the cloud would download it.
        if (Thumbs::HasThumbnail(e.Extension()) || !e.size || attributes == INVALID_FILE_ATTRIBUTES || (attributes & (FILE_ATTRIBUTE_OFFLINE | 0x00400000))) {
            return;
        }
        TextFormat format;
        const std::wstring text = DecodeText(ReadFileText(e.path, 256 << 10), format);
        for (wchar_t c : text) {
            if (c < 32 && c != L'\t' && c != L'\n' && c != L'\r' && c != L'\f') {
                return;
            }
        }
        for (size_t at = 0; at < text.size() && m_text.size() < 4000;) {
            const size_t end = std::min(text.find(L'\n', at), text.size());
            m_text.push_back(text.substr(at, std::min<size_t>(end - at, 400)));
            std::erase(m_text.back(), L'\r');
            std::replace(m_text.back().begin(), m_text.back().end(), L'\t', L' ');
            at = end + 1;
        }
        m_kind = m_text.empty() ? kOther : kText;
    }
    // The other pictures of the folder.
    void FindOthers() {
        const std::wstring folder = files::ParentOf(m_path);
        if (m_kind != kPicture || (folder == m_folder && std::find(m_others.begin(), m_others.end(), m_path) != m_others.end())) {
            return;
        }
        m_folder = folder;
        m_others.clear();
        files::Each(folder, [&](const WIN32_FIND_DATAW& data) {
            FileEntry e;
            e.name = data.cFileName;
            if (!(data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN)) && IsPicture(e.Extension()) && e.Extension() != L"svg") {
                m_others.push_back(files::Join(folder, e.name));
            }
            return m_others.size() < 20000;
        });
        std::sort(m_others.begin(), m_others.end(), [](auto& a, auto& b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; });
    }
    int Index() const {
        const auto at = std::find_if(m_others.begin(), m_others.end(), [&](auto& one) { return _wcsicmp(one.c_str(), m_path.c_str()) == 0; });
        return at == m_others.end() ? -1 : (int)(at - m_others.begin());
    }
    void Another(int step) {
        const int at = Index();
        if (m_kind == kPicture && at >= 0 && at + step >= 0 && at + step < (int)m_others.size()) {
            Go(m_others[at + step]);
        }
    }

    // ---- Pictures ----

    struct Shown {
        ComPtr<ID3D11ShaderResourceView> view;
        int width = 0, height = 0;
        double used = 0;
    };
    // How many pixels of the longest side are worth having.
    int Needed() const {
        const float w = Width(), h = Height() - m_barHeight;
        return std::clamp((int)(std::max(w, h) * std::max(1.0f, m_zoomTo)), 256, 8192);
    }
    Shown MakePicture(const Loaded& loaded) {
        Shown shown;
        if (!m_surface || loaded.pixels.empty()) {
            return shown;
        }
        D3D11_TEXTURE2D_DESC td{};
        td.Width = loaded.width, td.Height = loaded.height;
        td.MipLevels = td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data{loaded.pixels.data(), (UINT)loaded.width * 4, 0};
        ComPtr<ID3D11Texture2D> texture;
        if (SUCCEEDED(m_surface->Device()->CreateTexture2D(&td, &data, &texture))) {
            m_surface->Device()->CreateShaderResourceView(texture.Get(), nullptr, &shown.view);
        }
        shown.width = loaded.width, shown.height = loaded.height, shown.used = Seconds();
        return shown;
    }
    void Arrived() {
        std::vector<Loaded> done;
        {
            std::lock_guard lock(m_work->mutex);
            done.swap(m_work->done);
        }
        for (Loaded& loaded : done) {
            if (loaded.job.serial != m_serial) {
                continue;
            }
            if (loaded.job.kind == kPicture) {
                m_failed = !loaded.ok;
                if (loaded.ok) {
                    m_picture = MakePicture(loaded);
                    m_whole = loaded.whole;
                }
            } else if (loaded.job.page < 0) {
                m_failed = !loaded.ok, m_locked = loaded.locked;
                m_sizes = loaded.pages;
                m_pages.clear(), m_small.clear();
                if (m_locked) {
                    Focus(&m_password);
                }
            } else {
                (loaded.job.small ? m_small : m_pages)[loaded.job.page] = MakePicture(loaded);
            }
            Invalidate();
        }
    }
    // The size at which all of it fits.
    float Fit() const {
        const float w = Width(), h = Height() - m_barHeight;
        return m_whole.x > 0 ? std::min({w / m_whole.x, h / m_whole.y, std::max(1.0f, m_scale)}) : 1;
    }
    void Zoom(float by, V2 at) {
        const float was = m_zoomTo, most = m_kind == kPdf ? 5.0f : std::max(8.0f, 4 / std::max(Fit(), 0.01f));
        m_zoomTo = std::clamp(m_zoomTo * by, m_kind == kPdf ? 0.4f : 1.0f, most);
        if (std::fabs(m_zoomTo - 1) < 0.03f) {
            m_zoomTo = 1;
        }
        const float k = m_zoomTo / was;
        if (m_kind == kPdf) {
            m_scrollTo = (m_scrollTo + at.y - m_barHeight) * k - (at.y - m_barHeight);
            m_scroll.x = (m_scroll.x + at.y - m_barHeight) * k - (at.y - m_barHeight);
            m_zoom = {m_zoomTo, 0};
        } else {
            // What's under the cursor stays there.
            const V2 middle{Width() / 2, m_barHeight + (Height() - m_barHeight) / 2};
            m_panTo.x = (m_panTo.x - (at.x - middle.x)) * k + (at.x - middle.x);
            m_panTo.y = (m_panTo.y - (at.y - middle.y)) * k + (at.y - middle.y);
        }
        KeepPan();
        SetTimer(m_window, kSharper, 220, nullptr);
        Invalidate();
    }
    void KeepPan() {
        if (m_kind == kPdf) {
            const float most = std::max(0.0f, (PageWidth() - (Width() - ListWidth() - 40 * m_scale)) / 2);
            m_panTo = {std::clamp(m_panTo.x, -most, most), 0};
            return;
        }
        const float k = Fit() * m_zoomTo, w = std::max(0.0f, (m_whole.x * k - Width()) / 2), h = std::max(0.0f, (m_whole.y * k - (Height() - m_barHeight)) / 2);
        m_panTo.x = std::clamp(m_panTo.x, -w, w), m_panTo.y = std::clamp(m_panTo.y, -h, h);
    }
    void Turn() {
        m_turn = (m_turn + 1) % 4;
        m_zoomTo = 1, m_panTo = {};
        Ask({.path = m_path, .kind = kPicture, .size = Needed(), .turn = m_turn});
    }
    bool Moves(float dt) override {
        bool goes = false;
        for (auto [spring, to, tolerance] : {std::tuple{&m_zoom, m_zoomTo, 0.001f}, {&m_pan[0], m_panTo.x, 0.3f}, {&m_pan[1], m_panTo.y, 0.3f}}) {
            if (spring->IsAt(to, tolerance)) {
                *spring = {to, 0};
            } else {
                spring->Step(to, 420, 41, dt);
                goes = true;
            }
        }
        return goes;
    }

    // ---- Pages ----

    static constexpr float kListWidth = 132;
    // Only while the page leaves room for it.
    float ListWidth() const {
        const float list = kListWidth * m_scale, room = Width() - list - 40 * m_scale;
        return m_kind == kPdf && m_list && m_sizes.size() > 1 && std::min(room, 900 * m_scale) * m_zoom.x <= room + 20 * m_scale ? list : 0;
    }
    float PageWidth() const { return std::max(80.0f, std::min(Width() - ListWidth() - 40 * m_scale, 900 * m_scale) * m_zoom.x); }
    float PageHeight(int i) const { return PageWidth() * m_sizes[i].height / m_sizes[i].width; }
    float PageTop(int page) const {
        float y = 12 * m_scale;
        for (int i = 0; i < page; i++) {
            y += PageHeight(i) + 14 * m_scale;
        }
        return y;
    }
    int PageNow() const {
        float y = 12 * m_scale;
        for (int i = 0; i < (int)m_sizes.size(); i++) {
            y += PageHeight(i) + 14 * m_scale;
            if (y > m_scroll.x + (Height() - m_barHeight) * 0.4f) {
                return i;
            }
        }
        return std::max(0, (int)m_sizes.size() - 1);
    }

    // ---- What it looks like ----

    Palette Colors() const override {
        Palette p = Palette::Now();
        if (m_kind == kPicture || m_kind == kPdf) {
            p.back = p.dark ? Color{0.095f, 0.097f, 0.105f} : Color{0.90f, 0.905f, 0.915f};
        }
        return p;
    }

    void Page(Pen& pen, const Palette& c, float w, float h) override {
        const float s = m_scale;
        m_pictures.clear();
        m_full = 0;
        const float x = w / 2, y = (m_barHeight + h) / 2;
        auto message = [&](PCWSTR text, float dy) { pen.Text(text, {20 * s, y + dy - 20 * s, w - 20 * s, y + dy + 20 * s}, 15 * s, c.Ink(0.55f), false, Ui::Center); };
        if (m_kind == kNothing) {
            message(T(L"Przeciągnij tu zdjęcie albo plik PDF"), 0);
        } else if (m_kind == kPicture) {
            if (m_picture.view) {
                const float k = Fit() * m_zoom.x, pw = m_whole.x * k, ph = m_whole.y * k, px = x + m_pan[0].x, py = y + m_pan[1].x;
                const D2D_RECT_F r{std::round(px - pw / 2), std::round(py - ph / 2), std::round(px + pw / 2), std::round(py + ph / 2)};
                if (m_file.Extension() != L"jpg" && m_file.Extension() != L"jpeg") {
                    Checks(pen, c, r, w, h);
                }
                m_pictures.push_back({r, m_picture.view});
            } else if (m_failed) {
                message(T(L"Tego zdjęcia nie da się otworzyć"), 0);
            }
        } else if (m_kind == kPdf) {
            Document(pen, c, w, h);
        } else if (m_kind == kText) {
            const float line = 19 * s;
            const int first = std::max(0, (int)((m_scroll.x - 10 * s) / line));
            for (int i = first; i < (int)m_text.size(); i++) {
                const float top = m_barHeight + 10 * s + i * line - m_scroll.x;
                if (top > h) {
                    break;
                }
                pen.Text(m_text[i], {20 * s, top, w - 10 * s, top + line}, 13 * s, c.Ink(0.90f));
            }
            m_full = m_barHeight + 20 * s + m_text.size() * line;
        } else {
            // Its icon, and what's known about it.
            const float size = std::round(std::min(190 * s, (h - m_barHeight) * 0.46f));
            const D2D_RECT_F r{std::round(x - size / 2), std::round(y - size * 0.72f), std::round(x - size / 2) + size, std::round(y - size * 0.72f) + size};
            m_thumbs.Begin();
            if (m_file.folder) {
                glyphs::Folder(pen, r);
            } else if (const Thumbs::Picture* picture = m_surface ? m_thumbs.Get(m_surface->Device(), m_file, (int)size, true) : nullptr; picture && picture->view) {
                const float k = std::min(size / picture->width, size / picture->height), pw = picture->width * k / 2, ph = picture->height * k / 2;
                m_pictures.push_back({{x - pw, (r.top + r.bottom) / 2 - ph, x + pw, (r.top + r.bottom) / 2 + ph}, picture->view});
            } else {
                glyphs::Document(pen, r, m_file.Extension());
            }
            m_thumbs.End();
            pen.Text(m_file.name, {20 * s, r.bottom + 12 * s, w - 20 * s, r.bottom + 40 * s}, 18 * s, c.Ink(0.95f), true, Ui::Center);
            pen.Text(Facts(), {20 * s, r.bottom + 40 * s, w - 20 * s, r.bottom + 62 * s}, 13 * s, c.Ink(0.55f), false, Ui::Center);
        }
    }
    std::wstring Facts() const {
        SYSTEMTIME utc, local;
        WCHAR date[80] = L"", size[64] = L"";
        FileTimeToSystemTime(&m_file.time, &utc);
        SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local);
        GetDateFormatEx(IsPolish() ? L"pl-PL" : L"en-US", DATE_LONGDATE, &local, nullptr, date, ARRAYSIZE(date), nullptr);
        if (!m_file.folder) {
            StrFormatByteSizeW((LONGLONG)m_file.size, size, ARRAYSIZE(size));
        }
        return size[0] ? std::wstring(size) + L"   ·   " + date : date;
    }
    // What's behind a picture with holes.
    void Checks(Pen& pen, const Palette& c, const D2D_RECT_F& r, float w, float h) {
        const D2D_RECT_F in{std::max(r.left, 0.0f), std::max(r.top, m_barHeight), std::min(r.right, w), std::min(r.bottom, h)};
        const float size = 10 * m_scale;
        pen.Fill(in, 0, c.dark ? Color{0.20f, 0.20f, 0.21f} : Color{1, 1, 1});
        pen.t->PushAxisAlignedClip(&in, D2D1_ANTIALIAS_MODE_ALIASED);
        for (float y = in.top; y < in.bottom; y += size) {
            for (float x = in.left + ((int)((y - in.top) / size) % 2 ? size : 0); x < in.right; x += 2 * size) {
                pen.Fill({x, y, x + size, y + size}, 0, c.dark ? Color{0.25f, 0.25f, 0.26f} : Color{0.93f, 0.93f, 0.94f});
            }
        }
        pen.t->PopAxisAlignedClip();
    }
    void Document(Pen& pen, const Palette& c, float w, float h) {
        const float s = m_scale;
        if (m_locked) {
            const float x = w / 2, y = (m_barHeight + h) / 2;
            glyphs::Lock(pen, x, y - 62 * s, 44 * s, c.Ink(0.5f));
            pen.Text(T(L"Ten plik jest zabezpieczony hasłem"), {0, y - 30 * s, w, y - 4 * s}, 15 * s, c.Ink(0.75f), false, Ui::Center);
            PaintField(pen, c, m_password, {x - 130 * s, y + 8 * s, x + 130 * s, y + 40 * s}, 14 * s, kPasswordField);
            return;
        }
        if (m_failed) {
            pen.Text(T(L"Tego pliku nie da się otworzyć"), {0, m_barHeight, w, h}, 15 * s, c.Ink(0.55f), false, Ui::Center);
            return;
        }
        const float list = ListWidth(), pw = PageWidth(), x = list + (w - list - pw) / 2;
        const float dx = std::max(0.0f, (pw - (w - list - 40 * s)) / 2), at = x + std::clamp(m_pan[0].x, -dx, dx);
        float y = m_barHeight + 12 * s - m_scroll.x;
        std::vector<int> seen;
        for (int i = 0; i < (int)m_sizes.size(); i++) {
            const float ph = PageHeight(i);
            if (y < h && y + ph > m_barHeight) {
                const D2D_RECT_F r{std::round(at), std::round(y), std::round(at + pw), std::round(y + ph)};
                pen.Fill({r.left - 1, r.top - 1, r.right + 1, r.bottom + 2 * s}, 2 * s, {0, 0, 0, 0.18f});
                pen.Fill(r, 0, {1, 1, 1});
                seen.push_back(i);
                const auto page = m_pages.find(i);
                if (page != m_pages.end() && page->second.view) {
                    page->second.used = Seconds();
                    m_pictures.push_back({r, page->second.view});
                }
                if (page == m_pages.end() || std::abs(page->second.width - (int)pw) > 2) {
                    WantPage(i, (int)std::min(pw, 5000.0f), false);
                }
            }
            y += ph + 14 * s;
        }
        m_full = y + m_scroll.x;
        // Not more pages in memory than are needed.
        while (m_pages.size() > std::max<size_t>(4, seen.size() + 2)) {
            m_pages.erase(std::min_element(m_pages.begin(), m_pages.end(), [](auto& a, auto& b) { return a.second.used < b.second.used; }));
        }
        if (list > 0) {
            pen.Fill({0, 0, list, h}, 0, c.dark ? Color{0.13f, 0.133f, 0.14f} : Color{0.94f, 0.943f, 0.95f});
            const int now = PageNow();
            const float tw = 88 * s, x0 = (list - tw) / 2;
            // The one that's read is always in it.
            float all = 10 * s, own = 0;
            for (int i = 0; i < (int)m_sizes.size(); i++) {
                own = i == now ? all : own;
                all += tw * m_sizes[i].height / m_sizes[i].width + 30 * s;
            }
            const float scroll = std::clamp(own - (h - m_barHeight) * 0.35f, 0.0f, std::max(0.0f, all - (h - m_barHeight)));
            float ty = m_barHeight + 10 * s - scroll;
            for (int i = 0; i < (int)m_sizes.size(); i++) {
                const float th = tw * m_sizes[i].height / m_sizes[i].width;
                if (ty < h && ty + th > m_barHeight - 30 * s) {
                    const D2D_RECT_F r{std::round(x0), std::round(ty), std::round(x0 + tw), std::round(ty + th)};
                    if (i == now) {
                        pen.Fill({r.left - 5 * s, r.top - 5 * s, r.right + 5 * s, r.bottom + 5 * s}, 6 * s, c.accent);
                    }
                    pen.Fill(r, 0, {1, 1, 1});
                    const auto page = m_small.find(i);
                    if (page != m_small.end()) {
                        m_pictures.push_back({r, page->second.view});
                    } else {
                        WantPage(i, (int)tw, true);
                    }
                    pen.Text(Format(L"%d", i + 1), {0, r.bottom + 6 * s, list, r.bottom + 24 * s}, 11.5f * s, c.Ink(i == now ? 0.95f : 0.55f), i == now, Ui::Center);
                    Area(r, kPages + i, [this, i] { m_scrollTo = PageTop(i) - 12 * m_scale, KeepScroll(), Invalidate(); });
                }
                ty += th + 30 * s;
            }
        }
    }
    void WantPage(int page, int width, bool small) {
        // Not again while it's on its way.
        auto& asked = (small ? m_askedSmall : m_asked)[page];
        if (asked.first == width && Seconds() - asked.second < 3) {
            return;
        }
        if (!small && m_pages.contains(page) && m_zooming) {
            return;  // When the size stays for a moment.
        }
        asked = {width, Seconds()};
        Ask({.page = page, .path = m_path, .kind = kPdf, .size = width, .small = small});
    }
    void PaintPictures(GlassPainter& painter) override {
        for (auto& [r, view] : m_pictures) {
            painter.Picture(r, view.Get(), 1);
        }
    }

    void Top(Pen& pen, const Palette& c, float w) override {
        const float s = m_scale, y = m_barHeight / 2;
        float right = w - 24 * s;
        auto button = [&](int id, auto draw, std::function<void()> action, bool on = false, bool enabled = true) {
            RoundButton(pen, c, right, y, 32 * s, id, draw, std::move(action), on, enabled);
            right -= 36 * s;
        };
        if (m_kind != kNothing) {
            button(kDots, [&](float x, float y0, Color ink) {
                for (int i = -1; i <= 1; i++) {
                    pen.Dot(x + i * 5 * s, y0, 1.7f * s, ink);
                }
            }, [this, w] { More(w); });
        }
        if (m_kind == kPicture) {
            button(kTurn, [&](float x, float y0, Color ink) {
                pen.Arc(x, y0 + 0.6f * s, 6 * s, -0.9f, 4.2f, ink, 1.6f * s);
                pen.Path({{x + 0.6f * s, y0 - 6.8f * s}, {x + 4.2f * s, y0 - 4.2f * s}, {x + 3.4f * s, y0 - 8.6f * s}}, true, ink, 0);
            }, [this] { Turn(); });
        }
        if (m_kind == kPicture || m_kind == kPdf) {
            for (int k = 0; k < 2; k++) {
                button(k ? kLess : kMore, [&, k](float x, float y0, Color ink) {
                    pen.Arc(x - 1 * s, y0 - 1 * s, 5.4f * s, 0, 2 * glyphs::kPi, ink, 1.5f * s);
                    pen.Line(x + 3 * s, y0 + 3 * s, x + 6.6f * s, y0 + 6.6f * s, ink, 1.8f * s);
                    pen.Line(x - 3.4f * s, y0 - 1 * s, x + 1.4f * s, y0 - 1 * s, ink, 1.4f * s);
                    if (!k) {
                        pen.Line(x - 1 * s, y0 - 3.4f * s, x - 1 * s, y0 + 1.4f * s, ink, 1.4f * s);
                    }
                }, [this, k] { Zoom(k ? 1 / 1.3f : 1.3f, {Width() / 2, (m_barHeight + Height()) / 2}); }, false, m_kind == kPdf || !k || m_zoomTo > 1);
            }
        }
        if (m_quick) {
            const float width = PillButton(pen, c, T(L"Otwórz"), right + 16 * s, y, kOpenButton, [this] { OpenIt(); }, false, 0, Ui::Right);
            right -= width - 10 * s;
        }
        float left = 96 * s;
        const int at = Index();
        if (m_kind == kPicture && m_others.size() > 1 && at >= 0) {
            for (int k = 0; k < 2; k++) {
                RoundButton(pen, c, left + 14 * s, y, 32 * s, k ? kAfter : kBefore, [&](float x, float y0, Color ink) { glyphs::Chevron(pen, x, y0, 22 * s, ink, k == 0); }, [this, k] { Another(k ? 1 : -1); }, false,
                            k ? at + 1 < (int)m_others.size() : at > 0);
                left += 34 * s;
            }
            left += 6 * s;
        } else if (m_kind == kPdf && m_sizes.size() > 1) {
            RoundButton(pen, c, left + 14 * s, y, 32 * s, kList, [&](float x, float y0, Color ink) {
                pen.Stroke({x - 7 * s, y0 - 5.6f * s, x + 7 * s, y0 + 5.6f * s}, 2.4f * s, ink, 1.4f * s);
                pen.Line(x - 2.4f * s, y0 - 5 * s, x - 2.4f * s, y0 + 5 * s, ink, 1.4f * s);
            }, [this] { m_list = !m_list, Invalidate(); }, false);
            left += 40 * s;
        }
        std::wstring under;
        if (m_kind == kPicture && m_whole.x > 0) {
            under = Format(L"%d × %d", (int)m_whole.x, (int)m_whole.y);
            if (at >= 0 && m_others.size() > 1) {
                under += Format(T(L"  ·  %d z %d"), at + 1, (int)m_others.size());
            }
        } else if (m_kind == kPdf && !m_sizes.empty()) {
            under = Format(T(L"Strona %d z %d"), PageNow() + 1, (int)m_sizes.size());
        }
        const std::wstring name = m_kind == kNothing ? T(L"Podgląd") : m_file.name;
        if (under.empty()) {
            pen.Text(name, {left, 0, right, m_barHeight}, 14.5f * s, c.Ink(0.92f), true);
        } else {
            pen.Text(name, {left, y - 19 * s, right, y + 2 * s}, 14 * s, c.Ink(0.92f), true);
            pen.Text(under, {left, y, right, y + 18 * s}, 11.5f * s, c.Ink(0.52f));
        }
    }

    // ---- What can be done ----

    void OpenIt() {
        const std::wstring path = m_path;
        if (g_settings.files && m_file.folder) {
            taskbar::Spawn(L"--files \"" + path + L"\"");
        } else if (m_kind == kPicture || m_kind == kPdf) {
            taskbar::Spawn(L"--view \"" + path + L"\"");
        } else {
            ShellExecuteW(nullptr, nullptr, path.c_str(), nullptr, files::ParentOf(path).c_str(), SW_SHOWNORMAL);
        }
        PostMessageW(m_window, WM_CLOSE, 0, 0);
    }
    void More(float w) {
        MenuEntries entries;
        auto add = [&](PCWSTR name, std::function<void()> action, PCWSTR hint = L"") {
            MenuEntry e;
            e.text = name, e.action = std::move(action), e.hint = hint;
            entries.push_back(std::move(e));
        };
        const std::wstring path = m_path;
        add(T(L"Otwórz w innym programie..."), [this, path] {
            SHELLEXECUTEINFOW info{};
            info.cbSize = sizeof(info);
            info.fMask = SEE_MASK_INVOKEIDLIST;
            info.hwnd = m_window, info.lpVerb = L"openas", info.lpFile = path.c_str(), info.nShow = SW_SHOWNORMAL;
            m_asking = true;
            {
                DuringDialog during;
                ShellExecuteExW(&info);
            }
            m_asking = false;
        });
        add(T(L"Pokaż w Plikach"), [path] { taskbar::Spawn(L"--files \"" + std::wstring(kSelect) + path + L"\""); });
        add(T(L"Kopiuj"), [this] { CopyFile(); }, L"Ctrl+C");
        if (m_kind == kPicture || m_kind == kPdf) {
            add(T(L"Drukuj..."), [path] { ShellExecuteW(nullptr, L"print", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }, L"Ctrl+P");
        }
        if (m_kind == kPicture) {
            add(T(L"Ustaw jako tapetę"), [path] { SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, (void*)path.c_str(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE); });
            entries.push_back(MenuEntry::Line());
            add(T(L"Przenieś do Kosza"), [this] { ToBin(); }, L"Delete");
        }
        OpenMenu(std::move(entries), w - 10 * m_scale, m_barHeight - 2 * m_scale, Ui::Right);
    }
    void CopyFile() {
        // As a file, which can be pasted in a folder or in a message.
        const size_t size = sizeof(DROPFILES) + (m_path.size() + 2) * sizeof(wchar_t);
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, size);
        if (auto* drop = memory ? (DROPFILES*)GlobalLock(memory) : nullptr) {
            drop->pFiles = sizeof(DROPFILES), drop->fWide = TRUE;
            memcpy(drop + 1, m_path.c_str(), m_path.size() * sizeof(wchar_t));
            GlobalUnlock(memory);
            if (OpenClipboardSoon(m_window)) {
                EmptyClipboard();
                memory = SetClipboardData(CF_HDROP, memory) ? nullptr : memory;
                CloseClipboard();
            }
        }
        if (memory) {
            GlobalFree(memory);
        }
    }
    void ToBin() {
        const std::wstring path = m_path + std::wstring(1, L'\0');
        SHFILEOPSTRUCTW what{};
        what.hwnd = m_window, what.wFunc = FO_DELETE, what.pFrom = path.c_str(), what.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING | FOF_SILENT;
        const int at = Index();
        m_asking = true;  // Windows asks where there's no bin, such as on a USB stick.
        int result;
        {
            DuringDialog during;
            result = SHFileOperationW(&what);
        }
        m_asking = false;
        if (result == 0 && !what.fAnyOperationsAborted && at >= 0) {
            m_others.erase(m_others.begin() + at);
            Go(m_others.empty() ? L"" : m_others[std::min(at, (int)m_others.size() - 1)]);
        }
    }

    // ---- Keys and the mouse ----

    void Pressed(float x, float y, int clicks) override {
        if (m_kind == kPicture && y > m_barHeight) {
            if (clicks == 2) {
                m_zoomTo > 1 ? (void)(m_zoomTo = 1, m_panTo = {}, Invalidate()) : Zoom(std::max(2.0f, 1 / std::max(Fit(), 0.01f)), {x, y});
                return;
            }
            m_grab = {x, y};
        } else if (m_kind == kPdf && y > m_barHeight) {
            m_grab = {x, y};
        }
    }
    void DraggedTo(float x, float y) override {
        if (m_kind == kPdf && m_grab.x >= 0) {
            const float most = std::max(0.0f, (PageWidth() - (Width() - ListWidth() - 40 * m_scale)) / 2);
            m_panTo.x = std::clamp(m_panTo.x + x - m_grab.x, -most, most), m_pan[0] = {m_panTo.x, 0};
            m_scrollTo -= y - m_grab.y;
            KeepScroll();
            m_scroll = {m_scrollTo, 0};
            m_grab = {x, y};
            Invalidate();
            return;
        }
        if (m_kind == kPicture && m_grab.x >= 0) {
            m_panTo.x += x - m_grab.x, m_panTo.y += y - m_grab.y;
            m_grab = {x, y};
            KeepPan();
            m_pan[0] = {m_panTo.x, 0}, m_pan[1] = {m_panTo.y, 0};
            Invalidate();
        }
    }
    void Released() override { m_grab = {-1, -1}; }
    void Wheel(float steps, bool sideways) override {
        if (KeyDown(VK_CONTROL) || (m_kind == kPicture && !sideways)) {
            Zoom(std::pow(1.2f, steps), m_mouse);
        } else {
            UiApp::Wheel(steps, sideways);
        }
    }
    void PressedKey(WPARAM key) override {
        const bool ctrl = KeyDown(VK_CONTROL);
        const V2 middle{Width() / 2, (m_barHeight + Height()) / 2};
        if (m_quick && (key == VK_SPACE || key == VK_ESCAPE)) {
            PostMessageW(m_window, WM_CLOSE, 0, 0);
        } else if (key == VK_ESCAPE) {
            m_zoomTo > 1 ? (void)(m_zoomTo = 1, m_panTo = {}, Invalidate()) : (void)PostMessageW(m_window, WM_CLOSE, 0, 0);
        } else if (key == VK_ADD || key == VK_OEM_PLUS) {
            Zoom(1.3f, middle);
        } else if (key == VK_SUBTRACT || key == VK_OEM_MINUS) {
            Zoom(1 / 1.3f, middle);
        } else if (ctrl && key == '0') {
            m_zoomTo = 1, m_panTo = {};
            Invalidate();
        } else if (ctrl && key == 'C') {
            CopyFile();
        } else if (ctrl && key == 'P' && (m_kind == kPicture || m_kind == kPdf)) {
            ShellExecuteW(nullptr, L"print", m_path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        } else if (ctrl && key == 'R' && m_kind == kPicture) {
            Turn();
        } else if (m_kind == kPicture && (key == VK_LEFT || key == VK_RIGHT)) {
            Another(key == VK_LEFT ? -1 : 1);
        } else if (m_kind == kPicture && key == VK_DELETE) {
            ToBin();
        } else if (key == VK_RETURN && m_quick) {
            OpenIt();
        } else if (m_kind == kPdf || m_kind == kText) {
            const float page = Height() - m_barHeight - 40 * m_scale;
            m_scrollTo += key == VK_DOWN ? 60 * m_scale : key == VK_UP ? -60 * m_scale : key == VK_NEXT || key == VK_SPACE ? page : key == VK_PRIOR ? -page : 0;
            m_scrollTo = key == VK_HOME ? 0 : key == VK_END ? m_full : m_scrollTo;
            KeepScroll();
            Invalidate();
        }
    }
    bool FieldKey(TextField&, WPARAM key) override {
        if (key == VK_RETURN) {
            m_locked = false;
            Ask({.path = m_path, .password = m_password.text, .kind = kPdf});
            m_password.Set(L"");
            Focus(nullptr);
            return true;
        }
        return false;
    }
    void Dropped(const std::vector<std::wstring>& paths) override {
        if (!paths.empty()) {
            Go(paths[0]);
        }
    }
    void Resized() override {
        KeepPan();
        SetTimer(m_window, kSharper, 220, nullptr);
    }
    void Activated(bool active) override {
        if (m_quick && !active && !m_asking) {
            PostMessageW(m_window, WM_CLOSE, 0, 0);
        }
    }
    LRESULT Other(UINT message, WPARAM wParam, LPARAM lParam) override {
        if (message == kLoaded) {
            Arrived();
            return 0;
        }
        if (message == kThumbs) {
            if (m_thumbs.Arrived()) {
                Invalidate();
            }
            return 0;
        }
        if (message == WM_TIMER && wParam == kSharper) {
            // Now with as many pixels as can be seen.
            KillTimer(m_window, kSharper);
            if (m_kind == kPicture && m_picture.view && Needed() > std::max(m_picture.width, m_picture.height) && std::max(m_whole.x, m_whole.y) > std::max(m_picture.width, m_picture.height)) {
                Ask({.path = m_path, .kind = kPicture, .size = Needed(), .turn = m_turn});
            }
            Invalidate();
            return 0;
        }
        return UiApp::Other(message, wParam, lParam);
    }
    void LostSurface() override {
        m_pictures.clear(), m_pages.clear(), m_small.clear();
        m_asked.clear(), m_askedSmall.clear();
        m_picture = {};
        m_thumbs.Clear();
        if (m_kind == kPicture) {
            Ask({.path = m_path, .kind = kPicture, .size = Needed(), .turn = m_turn});
        }
    }

    std::shared_ptr<Work> m_work;
    std::wstring m_path, m_folder;
    FileEntry m_file;
    std::vector<std::wstring> m_others, m_text;
    Kind m_kind = kNothing;
    int m_serial = 0, m_turn = 0;
    bool m_quick = false, m_asking = false, m_failed = false, m_locked = false, m_list = true, m_zooming = false;
    Shown m_picture;
    V2 m_whole{0, 0}, m_panTo{0, 0}, m_grab{-1, -1};
    Spring m_zoom{1, 0};
    std::array<Spring, 2> m_pan{};
    float m_zoomTo = 1;
    std::vector<Pdf::Size> m_sizes;
    std::map<int, Shown> m_pages, m_small;
    std::map<int, std::pair<int, double>> m_asked, m_askedSmall;
    std::vector<std::pair<D2D_RECT_F, ComPtr<ID3D11ShaderResourceView>>> m_pictures;
    Thumbs m_thumbs;
    TextField m_password;
};
