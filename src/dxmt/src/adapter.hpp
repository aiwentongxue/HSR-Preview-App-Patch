#pragma once
#include "metal.hpp"
#include "extensions.hpp"
// Native DXGI selects the display adapter. WineMetal supplies its real Metal device.
// DXMT COM interfaces are described in 3Shain/dxmt src/dxgi/dxgi_interfaces.h.
namespace interop {
constexpr GUID metalAdapter = {
    0xacdf3ef1, 0xb33a, 0x4cb6, {0x97, 0xbd, 0x1c, 0x19, 0x74, 0x82, 0x7e, 0x6d}};
constexpr GUID metalPresentation = {
    0x6c030003, 0x460a, 0x4b19, {0x90, 0x9b, 0x38, 0xf9, 0x7d, 0x20, 0x3e, 0x45}};
using BuildDevice = HRESULT(WINAPI *)(IDXGIFactory *, IDXGIAdapter *, UINT, const D3D_FEATURE_LEVEL *,
                                      UINT, ID3D11Device **);
struct Presentation : IUnknown {
  virtual HRESULT STDMETHODCALLTYPE CreateSwapChain(IDXGIFactory1 *, HWND,
                                                    const DXGI_SWAP_CHAIN_DESC1 *,
                                                    const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *,
                                                    IDXGISwapChain1 **) = 0;
};
struct OpenArgs {
  LUID luid;
  UINT adapter;
};
struct ExtAdapter : IDXGIAdapter4 {
  virtual Ref STDMETHODCALLTYPE GetMTLDevice() = 0;
  virtual UINT STDMETHODCALLTYPE GetLocalD3DKMT() = 0;
};
struct Adapter final : ExtAdapter {
private:
  ComPtr<IDXGIAdapter1> base;
  ComPtr<IDXGIAdapter2> v2;
  ComPtr<IDXGIFactory1> parent;
  Metal metal{};
  Ref gpu = 0;
  ExtensionIDs renderer;
  template <class T> HRESULT describe(T *p, HRESULT hr) const {
    if (SUCCEEDED(hr) && p && renderer) {
      p->VendorId = renderer.vendor;
      p->DeviceId = renderer.device;
    }
    return hr;
  }
  UINT kmt = 0;
  LONG refs = 1;
  using Close = LONG(WINAPI *)(const UINT *);
  Close closeAdapter = nullptr;
  ~Adapter() {
    if (kmt && closeAdapter)
      closeAdapter(&kmt);
    if (gpu)
      metal.release(gpu);
  }

public:
  void selectRenderer(ID3D11Device *device) { renderer = extensionIDs(device); }
  HRESULT setup(IDXGIAdapter *a, IDXGIFactory1 *f) {
    if (!a || !f || FAILED(a->QueryInterface(IID_PPV_ARGS(&base))) || !metal.bind())
      return E_NOINTERFACE;
    parent = f;

    base.As(&v2);
    DXGI_ADAPTER_DESC1 desc{};
    HRESULT hr = base->GetDesc1(&desc);
    if (FAILED(hr))
      return hr;
    if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) || desc.VendorId != 0x106b)
      return DXGI_ERROR_UNSUPPORTED;
    char name[512] = {};
    if (!WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name, sizeof(name), nullptr, nullptr))
      return E_FAIL;
    Ref pool = metal.pool();
    Ref list = metal.devices();
    auto count = list ? metal.count(list) : 0;
    for (Ref i = 0; i < count; i++) {
      auto dev = metal.at(list, i);
      char label[512] = {};
      if (!dev || !metal.utf8(metal.name(dev), label, sizeof(label), 4))
        continue;
      if (std::strcmp(label, name) != 0)
        continue;
      if (count != 1 && __builtin_bswap64(metal.regid(dev)) != id64(desc.AdapterLuid))
        continue;
      metal.retain(dev);
      gpu = dev;
      break;
    }
    if (list)
      metal.release(list);
    if (pool)
      metal.release(pool);
    if (!gpu)
      return DXGI_ERROR_NOT_FOUND;
    HMODULE g = GetModuleHandleW(L"gdi32.dll");
    auto open = fn<LONG(WINAPI *)(OpenArgs *)>(g, "D3DKMTOpenAdapterFromLuid");
    closeAdapter = fn<Close>(g, "D3DKMTCloseAdapter");
    OpenArgs opt{desc.AdapterLuid, 0};
    if (open && closeAdapter && open(&opt) == 0)
      kmt = opt.adapter;
    report("[MetalAdapter] name=%s vendor=%04x luid=%016llx metal=%016llx kmt=%u\n", name,
           desc.VendorId, id64(desc.AdapterLuid), metal.regid(gpu), kmt != 0);
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
  ULONG STDMETHODCALLTYPE Release() override {
    LONG n = InterlockedDecrement(&refs);
    if (!n)
      delete this;
    return n;
  }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **p) override {
    if (!p)
      return E_POINTER;
    *p = nullptr;
    if (id == __uuidof(IUnknown) || id == __uuidof(IDXGIObject) || id == __uuidof(IDXGIAdapter) ||
        id == __uuidof(IDXGIAdapter1) || id == __uuidof(IDXGIAdapter2) ||
        id == __uuidof(IDXGIAdapter3) || id == __uuidof(IDXGIAdapter4) || id == metalAdapter) {
      *p = static_cast<ExtAdapter *>(this);
      AddRef();
      return S_OK;
    }
    return E_NOINTERFACE;
  }
  HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID g, UINT n, const void *p) override {
    return base->SetPrivateData(g, n, p);
  }
  HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID g, const IUnknown *p) override {
    return base->SetPrivateDataInterface(g, p);
  }
  HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID g, UINT *n, void *p) override {
    return base->GetPrivateData(g, n, p);
  }
  HRESULT STDMETHODCALLTYPE GetParent(REFIID id, void **p) override {
    return parent->QueryInterface(id, p);
  }
  HRESULT STDMETHODCALLTYPE EnumOutputs(UINT n, IDXGIOutput **out) override {
    return base->EnumOutputs(n, out);
  }
  HRESULT STDMETHODCALLTYPE GetDesc(DXGI_ADAPTER_DESC *p) override {
    return describe(p, base->GetDesc(p));
  }
  HRESULT STDMETHODCALLTYPE CheckInterfaceSupport(REFGUID id, LARGE_INTEGER *v) override {
    return base->CheckInterfaceSupport(id, v);
  }
  HRESULT STDMETHODCALLTYPE GetDesc1(DXGI_ADAPTER_DESC1 *p) override {
    return describe(p, base->GetDesc1(p));
  }
  HRESULT STDMETHODCALLTYPE GetDesc2(DXGI_ADAPTER_DESC2 *p) override {
    if (!p)
      return E_INVALIDARG;
    if (v2)
      return describe(p, v2->GetDesc2(p));
    *p = {};
    DXGI_ADAPTER_DESC1 d{};
    HRESULT h = GetDesc1(&d);
    if (SUCCEEDED(h))
      std::memcpy(p, &d, offsetof(DXGI_ADAPTER_DESC1, Flags) + sizeof(UINT));
    return h;
  }
  HRESULT STDMETHODCALLTYPE RegisterHardwareContentProtectionTeardownStatusEvent(HANDLE,
                                                                                 DWORD *) override {
    return DXGI_ERROR_UNSUPPORTED;
  }
  void STDMETHODCALLTYPE UnregisterHardwareContentProtectionTeardownStatus(DWORD) override {}
  HRESULT STDMETHODCALLTYPE QueryVideoMemoryInfo(UINT i, DXGI_MEMORY_SEGMENT_GROUP grp,
                                                 DXGI_QUERY_VIDEO_MEMORY_INFO *out) override {
    if (!out || i || UINT(grp) > 1)
      return E_INVALIDARG;
    *out = {};
    auto budget = fn<Ref(WINAPI *)(Ref)>(metal.m, "MTLDevice_recommendedMaxWorkingSetSize");
    auto usage = fn<Ref(WINAPI *)(Ref)>(metal.m, "MTLDevice_currentAllocatedSize");
    if (!budget || !usage)
      return DXGI_ERROR_UNSUPPORTED;
    if (grp == DXGI_MEMORY_SEGMENT_GROUP_LOCAL) {
      out->Budget = budget(gpu);
      out->CurrentUsage = usage(gpu);
    }
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE SetVideoMemoryReservation(UINT, DXGI_MEMORY_SEGMENT_GROUP,
                                                      UINT64) override {
    return DXGI_ERROR_UNSUPPORTED;
  }
  HRESULT STDMETHODCALLTYPE RegisterVideoMemoryBudgetChangeNotificationEvent(HANDLE, DWORD *) override {
    return DXGI_ERROR_UNSUPPORTED;
  }
  void STDMETHODCALLTYPE UnregisterVideoMemoryBudgetChangeNotification(DWORD) override {}
  HRESULT STDMETHODCALLTYPE GetDesc3(DXGI_ADAPTER_DESC3 *p) override {
    if (!p)
      return E_INVALIDARG;
    DXGI_ADAPTER_DESC2 d{};
    HRESULT h = GetDesc2(&d);
    *p = {};
    static_assert(sizeof(*p) == sizeof(d));
    if (SUCCEEDED(h))
      std::memcpy(p, &d, sizeof d);
    return h;
  }
  Ref STDMETHODCALLTYPE GetMTLDevice() override { return gpu; }
  UINT STDMETHODCALLTYPE GetLocalD3DKMT() override { return kmt; }
};
inline HRESULT make(HMODULE dxmt, IDXGIFactory1 *factory, IDXGIAdapter *adapter, UINT flags,
                    const D3D_FEATURE_LEVEL *levels, UINT count, ID3D11Device **out) {
  auto build = fn<BuildDevice>(dxmt, "D3D11CoreCreateDevice");
  if (!build)
    return E_NOINTERFACE;
  ComPtr<Adapter> a;
  a.Attach(new (std::nothrow) Adapter());
  if (!a)
    return E_OUTOFMEMORY;
  HRESULT hr = a->setup(adapter, factory);
  if (FAILED(hr))
    return hr;
  hr = build(factory, a.Get(), flags, levels, count, out);
  if (SUCCEEDED(hr) && out && *out)
    a->selectRenderer(*out);
  return hr;
}
} // namespace interop
