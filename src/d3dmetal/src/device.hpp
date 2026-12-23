#pragma once
#include "presentation.hpp"
#include "host.hpp"
#include "abi.h"

struct Provider {
  Host host;
  HRESULT status = E_FAIL;
  Provider() {
    constexpr DWORD search = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32;
    wchar_t location[2048]{};
    if (!cxFile(location, LR"(\lib\apple_gptk\wine\aarch64-windows\d3d11.dll)"))
      return;
    HMODULE apple = LoadLibraryExW(location, nullptr, search);
    if (!apple || apple == GetModuleHandleW(LR"(C:\windows\system32\d3d11.dll)") ||
        !GetProcAddress(apple, "D3D11CreateDevice"))
      return;
    status = host.load();
  }
  template <class T> HRESULT request(UINT index, T &r) const {
    if (FAILED(status))
      return status;
    r.version = INTEROP_VERSION;
    r.hr = E_FAIL;
    auto code = host.call(host.module[1], index, &r);
    if (code != 0) {
      report("[D3DMAdapter] host op=%u status=%08lx\n", index, code);
      return E_FAIL;
    }
    return r.hr;
  }
};
inline const Provider &provider() {
  static const Provider driver;
  return driver;
}
class Device final : public ID3D11Device5, public IDXGIDevice1, public interop::Presenter {
  LONG refs = 1, latency = 3;
  ComPtr<ID3D11Device> d0;
  ComPtr<ID3D11Device1> d1;
  ComPtr<ID3D11Device2> d2;
  ComPtr<ID3D11Device3> d3;
  ComPtr<ID3D11Device4> d4;
  ComPtr<ID3D11Device5> d5;
  ComPtr<IDXGIAdapter> adapter;
  ComPtr<IDXGIFactory1> factory;
  interop::PresentMethods methods;

public:
  Device(ID3D11Device *device, IDXGIAdapter *a, IDXGIFactory1 *f) : d0(device), adapter(a), factory(f) {
    d0.As(&d1);
    d0.As(&d2);
    d0.As(&d3);
    d0.As(&d4);
    d0.As(&d5);
  }
  HRESULT bind() { return methods.attach(factory.Get()); }
  IDXGIFactory1 *parent() const { return factory.Get(); }
  ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
  ULONG STDMETHODCALLTYPE Release() override {
    auto n = InterlockedDecrement(&refs);
    if (n == 0)
      delete this;
    return n;
  }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (id == IID_IUnknown || id == __uuidof(ID3D11Device) || (id == __uuidof(ID3D11Device1) && d1) ||
        (id == __uuidof(ID3D11Device2) && d2) || (id == __uuidof(ID3D11Device3) && d3) ||
        (id == __uuidof(ID3D11Device4) && d4) || (id == __uuidof(ID3D11Device5) && d5))
      *out = static_cast<ID3D11Device5 *>(this);
    else if (id == interop::ownerKey)
      *out = static_cast<interop::Presenter *>(this);
    else if (id == __uuidof(IDXGIObject) || id == __uuidof(IDXGIDevice) || id == __uuidof(IDXGIDevice1))
      *out = static_cast<IDXGIDevice1 *>(this);
    else if (id == __uuidof(ID3D11VideoDevice) || id == __uuidof(ID3D11VideoDevice1) ||
             id == __uuidof(ID3D11Multithread))
      return d0->QueryInterface(id, out);
    else
      return E_NOINTERFACE;
    AddRef();
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetParent(REFIID id, void **o) override {
    return adapter->QueryInterface(id, o);
  }
  HRESULT STDMETHODCALLTYPE GetAdapter(IDXGIAdapter **out) override {
    return out ? adapter.CopyTo(out) : E_POINTER;
  }
  HRESULT STDMETHODCALLTYPE CreateSurface(const DXGI_SURFACE_DESC *, UINT, DXGI_USAGE,
                                          const DXGI_SHARED_RESOURCE *, IDXGISurface **) override {
    return DXGI_ERROR_UNSUPPORTED;
  }
  HRESULT STDMETHODCALLTYPE QueryResourceResidency(IUnknown *const *, DXGI_RESIDENCY *, UINT) override {
    return DXGI_ERROR_UNSUPPORTED;
  }
  HRESULT STDMETHODCALLTYPE SetGPUThreadPriority(INT priority) override {
    return priority ? DXGI_ERROR_UNSUPPORTED : S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetGPUThreadPriority(INT *p) override {
    if (!p)
      return E_POINTER;
    *p = 0;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE SetMaximumFrameLatency(UINT n) override {
    if (n > 16)
      return E_INVALIDARG;
    InterlockedExchange(&latency, n ? n : 3);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetMaximumFrameLatency(UINT *n) override {
    if (!n)
      return E_POINTER;
    *n = InterlockedCompareExchange(&latency, 0, 0);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE legacy(DXGI_SWAP_CHAIN_DESC *, IDXGISwapChain **) override;
  HRESULT STDMETHODCALLTYPE modern(HWND, const DXGI_SWAP_CHAIN_DESC1 *,
                                   const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *, IDXGIOutput *,
                                   IDXGISwapChain1 **) override;
#include "device.inc"
};
