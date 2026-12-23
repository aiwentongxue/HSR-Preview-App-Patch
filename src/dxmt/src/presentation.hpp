#pragma once
#include "adapter.hpp"

namespace interop {
// Some clients create a swap chain on the original enumerating factory instead of
// asking the D3D device for its parent. Associate that factory with the Metal
// presenter for these two methods only. All other COM calls use the system DXGI.
// This is a per-factory, in-process data table. No code pages are written.
class PresentMethods final {
  using Legacy = HRESULT(STDMETHODCALLTYPE *)(IDXGIFactory2 *, IUnknown *, DXGI_SWAP_CHAIN_DESC *,
                                              IDXGISwapChain **);
  using Hwnd = HRESULT(STDMETHODCALLTYPE *)(IDXGIFactory2 *, IUnknown *, HWND,
                                            const DXGI_SWAP_CHAIN_DESC1 *,
                                            const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *, IDXGIOutput *,
                                            IDXGISwapChain1 **);
  // Layout of IDXGIFactory2 in dxgi1_2.h, including inherited methods.
  struct Table {
    void *base[10];
    Legacy swap;
    void *other[4];
    Hwnd window;
    void *tail[9];
  };
  static_assert(sizeof(Table) == 25 * sizeof(void *));
  // Two devices may share one native factory (rendering and video).
  // Keep native dispatch alive and restore it before the last parent reference
  // is released. The table is immutable for the lifetime of the module.
  inline static SRWLOCK lock = SRWLOCK_INIT;
  struct Guard {
    Guard() { AcquireSRWLockExclusive(&lock); }
    ~Guard() { ReleaseSRWLockExclusive(&lock); }
  };
  struct Entry {
    IDXGIFactory2 *instance;
    ULONG clients;
    Entry *next;
  };
  inline static Entry *live = nullptr;
  inline static Table *native = nullptr;
  inline static Table bridge{};
  Entry *lease = nullptr;
  static void *volatile *address(IDXGIFactory2 *f) {
    return reinterpret_cast<void *volatile *>(static_cast<void *>(f));
  }
  static ComPtr<IDXGIFactory2> outputFactory(IUnknown *device, IDXGIFactory2 *origin) {
    ComPtr<IDXGIFactory2> pf;
    if (!device)
      return pf;
    ComPtr<Presentation> pres;
    if (FAILED(device->QueryInterface(metalPresentation, (void **)pres.GetAddressOf())))
      return pf;
    ComPtr<IDXGIDevice> dx;
    ComPtr<IDXGIAdapter> a;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&dx))) || FAILED(dx->GetAdapter(&a)) ||
        FAILED(a->GetParent(IID_PPV_ARGS(&pf))) || pf.Get() == origin)
      pf.Reset();
    return pf;
  }
  static HRESULT STDMETHODCALLTYPE swap(IDXGIFactory2 *f, IUnknown *d, DXGI_SWAP_CHAIN_DESC *desc,
                                        IDXGISwapChain **out) {
    auto pf = outputFactory(d, f);
    if (!pf)
      return native->swap(f, d, desc, out);
    report("[MetalAdapter] Present via enumerating factory (CreateSwapChain)\n");
    return pf->CreateSwapChain(d, desc, out);
  }
  static HRESULT STDMETHODCALLTYPE window(IDXGIFactory2 *f, IUnknown *d, HWND w,
                                          const DXGI_SWAP_CHAIN_DESC1 *desc,
                                          const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fs, IDXGIOutput *o,
                                          IDXGISwapChain1 **out) {
    auto pf = outputFactory(d, f);
    if (!pf)
      return native->window(f, d, w, desc, fs, o, out);
    report("[MetalAdapter] Present via enumerating factory (CreateSwapChainForHwnd)\n");
    return pf->CreateSwapChainForHwnd(d, w, desc, fs, o, out);
  }

public:
  PresentMethods() = default;
  PresentMethods(const PresentMethods &) = delete;
  PresentMethods &operator=(const PresentMethods &) = delete;
  ~PresentMethods() {
    if (!lease)
      return;
    Guard guard;
    if (--lease->clients)
      return;
    auto prior = InterlockedCompareExchangePointer(address(lease->instance), native, &bridge);
    for (Entry **p = &live; *p; p = &(*p)->next)
      if (*p == lease) {
        *p = lease->next;
        break;
      }
    delete lease;
    report("[MetalAdapter] native factory restored=%u\n", prior == &bridge);
  }
  HRESULT attach(IDXGIFactory1 *factory) {
    if (lease)
      return E_UNEXPECTED;
    ComPtr<IDXGIFactory2> f;
    if (FAILED(factory->QueryInterface(IID_PPV_ARGS(&f))) ||
        static_cast<IDXGIFactory1 *>(f.Get()) != factory)
      return E_NOINTERFACE;
    ComPtr<IDXGIFactory3> newer;
    if (SUCCEEDED(f.As(&newer)))
      return DXGI_ERROR_UNSUPPORTED;
    Guard guard;
    for (auto p = live; p; p = p->next) {
      if (p->instance == f.Get()) {
        lease = p;
        ++p->clients;
        return S_OK;
      }
    }
    Table *prev;
    std::memcpy(&prev, f.Get(), sizeof prev);
    HMODULE dxgi = GetModuleHandleW(L"dxgi.dll");
    if (!dxgi || GetProcAddress(dxgi, "CreateDXGIFactory2"))
      return DXGI_ERROR_UNSUPPORTED;
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(prev, &info, sizeof(info)) || info.AllocationBase != dxgi ||
        !VirtualQuery(f.Get(), &info, sizeof(info)) || info.Protect != PAGE_READWRITE)
      return DXGI_ERROR_UNSUPPORTED;
    if (!native) {
      bridge = *prev;
      bridge.swap = swap;
      bridge.window = window;
      native = prev;
    }
    if (native != prev)
      return DXGI_ERROR_UNSUPPORTED;
    auto p = new (std::nothrow) Entry{f.Get(), 1, live};
    if (!p)
      return E_OUTOFMEMORY;
    if (InterlockedCompareExchangePointer(address(f.Get()), &bridge, prev) != prev) {
      delete p;
      return E_FAIL;
    }
    lease = live = p;
    return S_OK;
  }
};
} // namespace interop
