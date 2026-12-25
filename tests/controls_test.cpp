// A pretend async operation, to check the calls by number.
#include "../src/shell/controls.h"
struct Op : IInspectable { int kind; LONG n=1; int polls=0;
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID r, void** o) override { static const GUID a{0x36,0,0,{0xC0,0,0,0,0,0,0,0x46}}; if (IsEqualGUID(r,a)) { *o=&info; AddRef(); return 0;} *o=this; AddRef(); return 0; }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++n; } ULONG STDMETHODCALLTYPE Release() override { return --n; }
  HRESULT STDMETHODCALLTYPE GetIids(ULONG*, IID**) override { return 0; } HRESULT STDMETHODCALLTYPE GetRuntimeClassName(HSTRING*) override { return 0; } HRESULT STDMETHODCALLTYPE GetTrustLevel(TrustLevel*) override { return 0; }
  virtual HRESULT STDMETHODCALLTYPE put(void*) { return 0; } virtual HRESULT STDMETHODCALLTYPE get(void**) { return 0; }
  virtual HRESULT STDMETHODCALLTYPE Results(void** out) { if (kind) { *(BYTE*)out = 1; } else { *out=this; AddRef(); } return 0; }
  struct Info : IInspectable { Op* o; 
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; } ULONG STDMETHODCALLTYPE AddRef() override { return ++o->n; } ULONG STDMETHODCALLTYPE Release() override { return --o->n; }
    HRESULT STDMETHODCALLTYPE GetIids(ULONG*, IID**) override { return 0; } HRESULT STDMETHODCALLTYPE GetRuntimeClassName(HSTRING*) override { return 0; } HRESULT STDMETHODCALLTYPE GetTrustLevel(TrustLevel*) override { return 0; }
    virtual HRESULT STDMETHODCALLTYPE Id(unsigned*) { return 0; } virtual HRESULT STDMETHODCALLTYPE Status(int* s) { *s = ++o->polls > 3; return 0; } } info;
  Op(int k):kind(k){ info.o=this; } };
struct Obj : IInspectable { Op op{0}, flag{1};
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; } ULONG STDMETHODCALLTYPE AddRef() override { return 1; } ULONG STDMETHODCALLTYPE Release() override { return 1; }
  HRESULT STDMETHODCALLTYPE GetIids(ULONG*, IID**) override { return 0; } HRESULT STDMETHODCALLTYPE GetRuntimeClassName(HSTRING*) override { return 0; } HRESULT STDMETHODCALLTYPE GetTrustLevel(TrustLevel*) override { return 0; }
  virtual HRESULT STDMETHODCALLTYPE GetAsync(IUnknown** o) { op.AddRef(); *o=&op; return 0; } virtual HRESULT STDMETHODCALLTYPE SetAsync(int v, IUnknown** o) { if (v!=2) return E_FAIL; flag.AddRef(); *o=&flag; return 0; } };
int wmain() { static Obj o; { auto r = Modern::Wait(&o,6); if (r.Get()!=&o.op) return std::puts("FAILED wait"),1; auto f = Modern::Finish(&o,7,2); if (f.Get()!=&o.flag) return std::puts("FAILED finish"),1; }
  if (o.op.n!=1||o.flag.n!=1) return std::printf("FAILED count %ld %ld\n",o.op.n,o.flag.n),1; auto& m=Modern::Get(); std::printf("calls: ok, modern %d\n",(bool)m);
  Controls c; c.Start(MonitorFromPoint({0,0},1)); Sleep(3000); auto s=c.Get(); std::printf("brightness %.2f wifi %d bt %d media %d\n",s.brightness,s.wifi,s.bluetooth,s.hasMedia); c.SetBrightness(.5f); c.Do(Controls::kPlay); Sleep(1500); c.Stop(); Sleep(1500); std::puts("controls: ok"); }
