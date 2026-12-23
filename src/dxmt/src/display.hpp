#pragma once
#include "presentation.hpp"
namespace interop {
// Keep display enumeration and window association on the native DXGI factory.
// A device created by DXMT supplies its own Metal presentation implementation.
class Display final : public IDXGIFactory2 {
  ComPtr<IDXGIFactory1> f;
  ComPtr<IDXGIFactory2> v2;
  LONG refs = 1;
  PresentMethods methods;

public:
  HRESULT attach() { return methods.attach(f.Get()); }
  explicit Display(IDXGIFactory1 *orig) : f(orig) { f.As(&v2); }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **p) override {
    if (!p)
      return E_POINTER;
    *p = nullptr;
    if (id == __uuidof(IUnknown) || id == __uuidof(IDXGIObject) || id == __uuidof(IDXGIFactory) ||
        id == __uuidof(IDXGIFactory1) || (v2 && id == __uuidof(IDXGIFactory2))) {
      *p = static_cast<IDXGIFactory2 *>(this);
      AddRef();
      return S_OK;
    }
    return E_NOINTERFACE;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
  ULONG STDMETHODCALLTYPE Release() override {
    LONG n = InterlockedDecrement(&refs);
    if (!n)
      delete this;
    return n;
  }
  HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID g, UINT n, const void *p) override {
    return f->SetPrivateData(g, n, p);
  }
  HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID g, const IUnknown *p) override {
    return f->SetPrivateDataInterface(g, p);
  }
  HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID g, UINT *n, void *p) override {
    return f->GetPrivateData(g, n, p);
  }
  HRESULT STDMETHODCALLTYPE GetParent(REFIID id, void **p) override { return f->GetParent(id, p); }
  HRESULT STDMETHODCALLTYPE EnumAdapters(UINT i, IDXGIAdapter **p) override {
    return f->EnumAdapters(i, p);
  }
  HRESULT STDMETHODCALLTYPE MakeWindowAssociation(HWND w, UINT flags) override {
    return f->MakeWindowAssociation(w, flags);
  }
  HRESULT STDMETHODCALLTYPE GetWindowAssociation(HWND *w) override { return f->GetWindowAssociation(w); }
  HRESULT STDMETHODCALLTYPE CreateSoftwareAdapter(HMODULE h, IDXGIAdapter **p) override {
    return f->CreateSoftwareAdapter(h, p);
  }
  HRESULT STDMETHODCALLTYPE EnumAdapters1(UINT i, IDXGIAdapter1 **p) override {
    return f->EnumAdapters1(i, p);
  }
  BOOL STDMETHODCALLTYPE IsCurrent() override { return f->IsCurrent(); }
  BOOL STDMETHODCALLTYPE IsWindowedStereoEnabled() override {
    return v2 && v2->IsWindowedStereoEnabled();
  }
  HRESULT STDMETHODCALLTYPE GetSharedResourceAdapterLuid(HANDLE h, LUID *l) override {
    return v2 ? v2->GetSharedResourceAdapterLuid(h, l) : E_NOINTERFACE;
  }
  HRESULT STDMETHODCALLTYPE RegisterStereoStatusWindow(HWND w, UINT msg, DWORD *c) override {
    return v2 ? v2->RegisterStereoStatusWindow(w, msg, c) : E_NOINTERFACE;
  }
  HRESULT STDMETHODCALLTYPE RegisterStereoStatusEvent(HANDLE h, DWORD *c) override {
    return v2 ? v2->RegisterStereoStatusEvent(h, c) : E_NOINTERFACE;
  }
  void STDMETHODCALLTYPE UnregisterStereoStatus(DWORD c) override {
    if (v2)
      v2->UnregisterStereoStatus(c);
  }
  HRESULT STDMETHODCALLTYPE RegisterOcclusionStatusWindow(HWND w, UINT msg, DWORD *c) override {
    return v2 ? v2->RegisterOcclusionStatusWindow(w, msg, c) : E_NOINTERFACE;
  }
  HRESULT STDMETHODCALLTYPE RegisterOcclusionStatusEvent(HANDLE h, DWORD *c) override {
    return v2 ? v2->RegisterOcclusionStatusEvent(h, c) : E_NOINTERFACE;
  }
  void STDMETHODCALLTYPE UnregisterOcclusionStatus(DWORD c) override {
    if (v2)
      v2->UnregisterOcclusionStatus(c);
  }
  HRESULT STDMETHODCALLTYPE CreateSwapChainForComposition(IUnknown *dev, const DXGI_SWAP_CHAIN_DESC1 *d,
                                                          IDXGIOutput *o, IDXGISwapChain1 **p) override {
    return v2 ? v2->CreateSwapChainForComposition(dev, d, o, p) : E_NOINTERFACE;
  }
  HRESULT STDMETHODCALLTYPE CreateSwapChainForCoreWindow(IUnknown *dev, IUnknown *w,
                                                         const DXGI_SWAP_CHAIN_DESC1 *d, IDXGIOutput *o,
                                                         IDXGISwapChain1 **p) override {
    return v2 ? v2->CreateSwapChainForCoreWindow(dev, w, d, o, p) : E_NOINTERFACE;
  }
  HRESULT STDMETHODCALLTYPE CreateSwapChainForHwnd(IUnknown *dev, HWND w, const DXGI_SWAP_CHAIN_DESC1 *d,
                                                   const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *full,
                                                   IDXGIOutput *o, IDXGISwapChain1 **out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (!dev || !w || !d)
      return DXGI_ERROR_INVALID_CALL;
    ComPtr<Presentation> present;
    if (FAILED(dev->QueryInterface(metalPresentation, (void **)present.GetAddressOf())))
      return v2 ? v2->CreateSwapChainForHwnd(dev, w, d, full, o, out) : E_NOINTERFACE;
    if (o)
      return DXGI_ERROR_UNSUPPORTED;
    DXGI_SWAP_CHAIN_DESC1 swap = *d;
    RECT rect{};
    if (!GetClientRect(w, &rect))
      return DXGI_ERROR_INVALID_CALL;
    if (!swap.Width)
      swap.Width = rect.right > 0 ? UINT(rect.right) : 1;
    if (!swap.Height)
      swap.Height = rect.bottom > 0 ? UINT(rect.bottom) : 1;
    DXGI_SWAP_CHAIN_FULLSCREEN_DESC def{};
    def.Windowed = TRUE;
    HRESULT hr = present->CreateSwapChain(this, w, &swap, full ? full : &def, out);
    report("[MetalAdapter] swapchain=%ux%u buffers=%u format=%u result=%08lx\n", swap.Width, swap.Height,
           swap.BufferCount, swap.Format, hr);
    return hr;
  }
  HRESULT STDMETHODCALLTYPE CreateSwapChain(IUnknown *dev, DXGI_SWAP_CHAIN_DESC *d,
                                            IDXGISwapChain **out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (!d || !dev)
      return DXGI_ERROR_INVALID_CALL;
    const auto &size = d->BufferDesc;
    DXGI_SWAP_CHAIN_DESC1 desc{
        size.Width,     size.Height,    size.Format,          FALSE,         d->SampleDesc,
        d->BufferUsage, d->BufferCount, DXGI_SCALING_STRETCH, d->SwapEffect, DXGI_ALPHA_MODE_IGNORE,
        d->Flags};
    DXGI_SWAP_CHAIN_FULLSCREEN_DESC mode{size.RefreshRate, size.ScanlineOrdering, size.Scaling,
                                         d->Windowed};
    IDXGISwapChain1 *sw = nullptr;
    HRESULT hr = CreateSwapChainForHwnd(dev, d->OutputWindow, &desc, &mode, nullptr, &sw);
    *out = sw;
    return hr;
  }
};
} // namespace interop
