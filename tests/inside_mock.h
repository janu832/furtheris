// A pretend window tree of the framework, for the tests of the inside part.
#pragma once
#include <windows.h>
#include <ocidl.h>
#include <xamlom.h>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
#include "../src/inside/inside.h"
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::fflush(stdout); std::exit(1); } } while (0)

struct Node { InstanceHandle parent; std::wstring type, name; std::map<unsigned, InstanceHandle> own; };
static std::map<InstanceHandle, Node> g_nodes{
    {1, {0, L"Microsoft.UI.Xaml.Controls.Grid", L"Root", {}}}, {2, {1, L"Microsoft.UI.Xaml.Controls.TabViewItem", L"", {}}},
    {3, {2, L"Microsoft.UI.Xaml.Controls.Grid", L"TabContainer", {{9, 501}}}}, {4, {2, L"Microsoft.UI.Xaml.Controls.Border", L"TabSeparator", {{7, 500}}}},
    {5, {2, L"Microsoft.UI.Xaml.Shapes.Path", L"Other", {}}},
    {20, {1, L"Microsoft.UI.Xaml.Controls.TabView", L"Tabs", {}}}, {21, {1, L"NotepadXamlUI.MainMenuBar", L"", {}}},
    {22, {21, L"Microsoft.UI.Xaml.Controls.Grid", L"RootContainer", {{9, 501}}}}, {23, {22, L"Microsoft.UI.Xaml.Shapes.Rectangle", L"", {}}},
    {24, {5, L"Microsoft.UI.Xaml.Shapes.Rectangle", L"", {}}}};
static std::map<InstanceHandle, std::wstring> g_values{{500, L"0.9"}, {501, L"brush"}};
static InstanceHandle g_next = 1000;
static std::wstring Value(InstanceHandle h, unsigned index);
static HWND g_window;
static DWORD g_ui;
[[maybe_unused]] static int g_clears = 0, g_closed = 0;

struct Site : IVisualTreeService3, IXamlDiagnostics {
    IVisualTreeServiceCallback* callback = nullptr;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (id == __uuidof(IXamlDiagnostics)) *out = static_cast<IXamlDiagnostics*>(this);
        else if (id == IID_IUnknown || id == __uuidof(IVisualTreeService3)) *out = static_cast<IVisualTreeService3*>(this);
        else { *out = nullptr; return E_NOINTERFACE; }
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    static BSTR S(const std::wstring& s) { return SysAllocString(s.c_str()); }
    void Tell(InstanceHandle h, VisualMutationType what) {
        CHECK(GetCurrentThreadId() == g_ui);
        const Node& n = g_nodes[h];
        ParentChildRelation r{}; r.Parent = n.parent; r.Child = h;
        VisualElement e{}; e.Handle = h;
        if (what == Add) { e.Type = S(n.type); e.Name = S(n.name); e.SrcInfo.FileName = S(L"x"); e.SrcInfo.Hash = S(L"y"); }
        callback->OnVisualTreeChange(r, e, what);
    }
    HRESULT STDMETHODCALLTYPE AdviseVisualTreeChange(IVisualTreeServiceCallback* c) override {
        CHECK(GetCurrentThreadId() != g_ui);  // It would wait for itself.
        callback = c; c->AddRef();
        SendMessageW(g_window, WM_APP + 5, 0, (LPARAM)this);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE UnadviseVisualTreeChange(IVisualTreeServiceCallback*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetEnums(unsigned*, EnumType**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateInstance(BSTR, BSTR value, InstanceHandle* out) override { CHECK(GetCurrentThreadId() == g_ui); g_values[*out = g_next++] = value; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPropertyValuesChain(InstanceHandle h, unsigned* sources, PropertyChainSource** s, unsigned* values, PropertyChainValue** v) override {
        auto& own = g_nodes[h].own;
        *sources = 1; *s = (PropertyChainSource*)CoTaskMemAlloc(sizeof(PropertyChainSource)); **s = {}; (*s)->Source = BaseValueSourceLocal; (*s)->TargetType = S(L"t");
        *values = (unsigned)own.size(); *v = (PropertyChainValue*)CoTaskMemAlloc(sizeof(PropertyChainValue) * (own.size() + 1));
        unsigned i = 0;
        for (auto& [index, value] : own) { PropertyChainValue& p = (*v)[i++]; p = {}; p.Index = index; p.PropertyName = S(index == 7 ? L"Opacity" : index == 10 ? L"Color" : index == 9 ? L"Background" : L"CornerRadius"); p.Value = S(g_values[value]); p.Type = S(L"Double"); }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetProperty(InstanceHandle h, InstanceHandle value, unsigned index) override { CHECK(GetCurrentThreadId() == g_ui && g_values.contains(value)); g_nodes[h].own[index] = value; return S_OK; }
    HRESULT STDMETHODCALLTYPE ClearProperty(InstanceHandle h, unsigned index) override { g_nodes[h].own.erase(index); g_clears++; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCollectionCount(InstanceHandle, unsigned*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetCollectionElements(InstanceHandle, unsigned, unsigned*, CollectionElementValue**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE AddChild(InstanceHandle, InstanceHandle, unsigned) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RemoveChild(InstanceHandle, unsigned) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE ClearChildren(InstanceHandle) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetPropertyIndex(InstanceHandle, LPCWSTR name, unsigned* index) override {
        const std::wstring n = name;
        *index = n.ends_with(L"UIElement.Opacity") ? 7 : n.ends_with(L".CornerRadius") ? 8 : n.ends_with(L"Panel.Background") ? 9 : n.ends_with(L"SolidColorBrush.Color") ? 10 : n.ends_with(L"FrameworkElement.Margin") ? 11 : n.ends_with(L"FrameworkElement.MaxWidth") ? 12 : 0;
        return *index ? S_OK : E_INVALIDARG;
    }
    HRESULT STDMETHODCALLTYPE GetProperty(InstanceHandle h, unsigned index, InstanceHandle* value) override { *value = g_nodes[h].own[index]; return S_OK; }
    HRESULT STDMETHODCALLTYPE ReplaceResource(InstanceHandle, InstanceHandle, InstanceHandle) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RenderTargetBitmap(InstanceHandle, RenderTargetBitmapOptions, unsigned, unsigned, IBitmapData**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE ResolveResource(InstanceHandle, LPCWSTR, ResourceType, unsigned) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDictionaryItem(InstanceHandle, LPCWSTR, WINBOOL, InstanceHandle*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE AddDictionaryItem(InstanceHandle, InstanceHandle, InstanceHandle) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RemoveDictionaryItem(InstanceHandle, InstanceHandle) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDispatcher(IInspectable**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetUiLayer(IInspectable**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetApplication(IInspectable**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetIInspectableFromHandle(InstanceHandle, IInspectable**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetHandleFromIInspectable(IInspectable*, InstanceHandle*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE HitTest(RECT, unsigned*, InstanceHandle**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RegisterInstance(IInspectable*, InstanceHandle*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetInitializationData(BSTR* data) override { WCHAR path[MAX_PATH]; GetTempPathW(MAX_PATH, path); *data = S(std::wstring(path) + L"furtheris-inside.txt"); return S_OK; }
};
static Site g_site;

static LRESULT CALLBACK Proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_APP + 5) { for (auto& [h, n] : g_nodes) if (h != 501) ((Site*)b)->Tell(h, Add); return 0; }
    if (m == WM_NCHITTEST) return HTCLOSE;
    if (m == WM_CLOSE) { g_closed++; return 0; }
    return DefWindowProcW(w, m, a, b);
}
static void Wait(DWORD ms) {
    const DWORD until = GetTickCount() + ms;
    while ((LONG)(until - GetTickCount()) > 0) { MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg); Sleep(5); }
}
static std::wstring Value(InstanceHandle h, unsigned index) { auto& own = g_nodes[h].own; return own.contains(index) ? g_values[own[index]] : L"-"; }

