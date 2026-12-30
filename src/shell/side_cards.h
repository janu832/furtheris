// Live pictures of windows that are turned a bit, with round corners and smooth edges.
// Windows draws them itself, as a part of a scene of ours. The function for that isn't
// documented, so everything goes on without it where it doesn't work.
#pragma once
#include "../core/settings.h"
#include "layer.h"
#include "window_shapes.h"

class SideCards {
   public:
    struct Card {
        HTHUMBNAIL picture = nullptr;  // Goes away along with `inside`.
        ComPtr<IDCompositionVisual2> turned, cut, inside;
        ComPtr<IDCompositionMatrixTransform3D> matrix;
        SIZE size{};
    };

    // In a row, from left to right: `far` is how high the side that's turned away is.
    static constexpr float kFar = 0.86f, kWide = 0.90f;

    HWND Window() const { return m_layer.Window(); }
    // Whether it can be used. Asked once.
    bool Ready() {
        if (m_state) {
            return m_state > 0;
        }
        m_state = -1;
        if (g_testDraw) {
            return false;
        }
        // If it ended the program the last time, it isn't tried again before the next version.
        const std::string version = Utf8(kVersion);
        if (ReadFileText(StateFile()) == version) {
            Log(L"Turned pictures don't work here");
            return false;
        }
        m_make = (Make)(void*)GetProcAddress(GetModuleHandleW(L"dwmapi.dll"), MAKEINTRESOURCEA(147));
        HRESULT hr = m_make ? DCompositionCreateDevice3(nullptr, IID_PPV_ARGS(&m_device)) : E_NOTIMPL;
        if (SUCCEEDED(hr)) hr = m_layer.Create(L"FurtherisCards") ? S_OK : E_FAIL;
        if (SUCCEEDED(hr)) hr = m_device->CreateTargetForHwnd(m_layer.Window(), TRUE, &m_target);
        if (SUCCEEDED(hr)) hr = m_device->CreateVisual(&m_root);
        if (SUCCEEDED(hr)) hr = m_target->SetRoot(m_root.Get());
        if (FAILED(hr)) {
            Log(Format(L"No turned pictures: 0x%08X", hr));
            Destroy();
            return false;
        }
        m_state = 1;
        return true;
    }
    void Destroy() {
        m_root = nullptr;
        m_target = nullptr;
        m_device = nullptr;
        m_layer.Destroy();
    }

    // `part` of the window's picture, which is drawn as big as `size`.
    std::unique_ptr<Card> Add(HWND window, const RECT& part, SIZE size, float radius) {
        if (!Ready()) {
            return nullptr;
        }
        auto card = std::make_unique<Card>();
        card->size = size;
        DWM_THUMBNAIL_PROPERTIES p{};
        constexpr DWORD kIn3D = 0x4000000;
        p.dwFlags = DWM_TNP_SOURCECLIENTAREAONLY | DWM_TNP_VISIBLE | DWM_TNP_RECTDESTINATION | DWM_TNP_RECTSOURCE | DWM_TNP_OPACITY | kIn3D;
        p.fVisible = TRUE;
        p.opacity = 255;
        p.rcSource = part;
        p.rcDestination = {0, 0, size.cx, size.cy};
        const bool first = !std::exchange(m_tried, true);
        if (first) {
            WriteFileText(StateFile(), Utf8(kVersion), false);
        }
        HRESULT hr = m_make(m_layer.Window(), window, 2, &p, m_device.Get(), (void**)card->inside.GetAddressOf(), &card->picture);
        if (first) {
            DeleteFileW(StateFile().c_str());
            Log(Format(L"Turned pictures: 0x%08X", hr));
        }
        ComPtr<IDCompositionRectangleClip> clip;
        if (SUCCEEDED(hr) && !card->inside) hr = E_FAIL;
        if (SUCCEEDED(hr)) hr = m_device->CreateVisual(&card->turned);
        if (SUCCEEDED(hr)) hr = m_device->CreateVisual(&card->cut);
        if (SUCCEEDED(hr)) hr = m_device->CreateMatrixTransform3D(&card->matrix);
        if (SUCCEEDED(hr)) hr = m_device->CreateRectangleClip(&clip);
        if (SUCCEEDED(hr)) {
            clip->SetLeft(0.0f), clip->SetTop(0.0f), clip->SetRight((float)size.cx), clip->SetBottom((float)size.cy);
            clip->SetTopLeftRadiusX(radius), clip->SetTopLeftRadiusY(radius), clip->SetTopRightRadiusX(radius), clip->SetTopRightRadiusY(radius);
            clip->SetBottomLeftRadiusX(radius), clip->SetBottomLeftRadiusY(radius), clip->SetBottomRightRadiusX(radius), clip->SetBottomRightRadiusY(radius);
            card->cut->SetClip(clip.Get());
            for (IDCompositionVisual2* visual : {card->turned.Get(), card->cut.Get(), card->inside.Get()}) {
                visual->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
                visual->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR);
            }
            card->cut->AddVisual(card->inside.Get(), FALSE, nullptr);
            card->turned->AddVisual(card->cut.Get(), FALSE, nullptr);
            hr = card->turned->SetEffect(card->matrix.Get());
        }
        if (FAILED(hr)) {
            Log(Format(L"No turned picture: 0x%08X", hr));
            m_state = -1;
            return nullptr;
        }
        return card;
    }
    // All of them, the last one on top.
    void Order(const std::vector<Card*>& cards) {
        if (!m_root) {
            return;
        }
        m_root->RemoveAllVisuals();
        IDCompositionVisual* below = nullptr;
        for (Card* card : cards) {
            m_root->AddVisual(card->turned.Get(), below != nullptr, below);
            below = card->turned.Get();
        }
    }
    // `to` is in the window. `turn` is 0 for flat and 1 for all of it, away from the edge
    // of the screen that it's at.
    static D3DMATRIX Turned(SIZE size, const Box& to, float turn, bool right) {
        const float w = (float)size.cx, h = (float)size.cy;
        const float q = 1 / (1 - (1 - kFar) * turn), wide = 1 - (1 - kWide) * turn;
        D3DMATRIX m{};
        float at[4][4]{};
        // Points are divided by how far away they are, which goes from 1 to `q`.
        const float g = (q - 1) / w, a = wide * q;
        if (!right) {
            at[0][0] = a, at[0][1] = h / 2 * g, at[0][3] = g, at[3][3] = 1;
        } else {
            at[0][0] = a - w * g, at[0][1] = -h / 2 * g, at[0][3] = -g, at[3][0] = w * (q - a), at[3][1] = h / 2 * (q - 1), at[3][3] = q;
        }
        at[1][1] = at[2][2] = 1;
        // Bigger, and to its place.
        const float sx = to.W() / w, sy = to.H() / h, tx = to.left, ty = to.top;
        for (int i = 0; i < 4; i++) {
            at[i][0] = at[i][0] * sx + tx * at[i][3];
            at[i][1] = at[i][1] * sy + ty * at[i][3];
        }
        static_assert(sizeof(m) == sizeof(at));
        memcpy(&m, at, sizeof(m));
        return m;
    }
    static void Place(Card& card, Box to, float turn, bool right, bool visible) {
        if (!visible) {
            to.left -= 20000, to.right -= 20000;
        }
        card.matrix->SetMatrix(Turned(card.size, to, turn, right));
    }
    void Commit() {
        if (m_device) {
            m_device->Commit();
        }
    }
    void Show(const RECT& r) { m_layer.Show(r); }
    void Hide() { m_layer.Hide(); }
    void Under(HWND window) { SetWindowPos(m_layer.Window(), window, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE); }

   private:
    using Make = HRESULT(WINAPI*)(HWND, HWND, DWORD, DWM_THUMBNAIL_PROPERTIES*, void*, void**, HTHUMBNAIL*);
    static std::wstring StateFile() { return DataFolder() + L"\\cards.state"; }

    int m_state = 0;  // 1 if it works, -1 if it doesn't.
    bool m_tried = false;
    Make m_make = nullptr;
    Layer m_layer;
    ComPtr<IDCompositionDesktopDevice> m_device;
    ComPtr<IDCompositionTarget> m_target;
    ComPtr<IDCompositionVisual2> m_root;
};
