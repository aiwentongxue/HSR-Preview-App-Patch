// D3D11 frontend for using the system DXGI adapter with the DXMT Metal backend.
#include "display.hpp"
namespace {
HMODULE driver() {
  static HMODULE core = []() {
    wchar_t location[2048]{};
    if (!cxFile(location, LR"(\lib\dxmt\aarch64-windows\d3d11.dll)"))
      return HMODULE{};
    HMODULE h = LoadLibraryExW(location, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (h && h == GetModuleHandleW(LR"(C:\windows\system32\d3d11.dll)"))
      return HMODULE{};
    if (!h) {
      DWORD e = GetLastError();
      report("[MetalAdapter] backend load=%lu\n", e);
    }
    return h;
  }();
  return core;
}
HRESULT create(IDXGIAdapter *a, D3D_DRIVER_TYPE type, HMODULE software, UINT flags,
               const D3D_FEATURE_LEVEL *lv, UINT n, UINT sdk, const DXGI_SWAP_CHAIN_DESC *desc,
               IDXGISwapChain **swap, ID3D11Device **device, D3D_FEATURE_LEVEL *level,
               ID3D11DeviceContext **ctx) {
  if (device)
    *device = nullptr;
  if (ctx)
    *ctx = nullptr;
  if (swap)
    *swap = nullptr;
  if (level)
    *level = D3D_FEATURE_LEVEL(0);
  if ((swap && !desc) || sdk != D3D11_SDK_VERSION || (!lv && n))
    return E_INVALIDARG;
  if (software || (a ? type != D3D_DRIVER_TYPE_UNKNOWN : type != D3D_DRIVER_TYPE_HARDWARE))
    return DXGI_ERROR_UNSUPPORTED;
  ComPtr<IDXGIFactory1> factory;
  ComPtr<IDXGIAdapter> selected;
  HRESULT hr;
  if (a) {
    selected = a;
    hr = a->GetParent(IID_PPV_ARGS(&factory));
  } else {
    hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr))
      hr = factory->EnumAdapters(0, &selected);
  }
  if (FAILED(hr))
    return hr;
  ComPtr<interop::Display> display;
  display.Attach(new (std::nothrow) interop::Display(factory.Get()));
  if (!display)
    return E_OUTOFMEMORY;
  HMODULE core = driver();
  if (!core)
    return HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND);
  ComPtr<ID3D11Device> result;
  hr = interop::make(core, display.Get(), selected.Get(), flags, lv, n, &result);
  report("[MetalAdapter] device=%08lx adapter=%s flags=%x level=%x\n", hr, a ? "explicit" : "default",
         flags, result ? result->GetFeatureLevel() : 0);
  if (FAILED(hr))
    return hr;
  if (!result)
    return E_FAIL;
  if (a) {
    HRESULT compat = display->attach();
    report("[MetalAdapter] adapter factory presentation=%08lx\n", compat);
    if (FAILED(compat))
      return compat;
  }
  if (swap) {
    auto spec = *desc;
    hr = display->CreateSwapChain(result.Get(), &spec, swap);
    if (FAILED(hr))
      return hr;
  }
  if (ctx)
    result->GetImmediateContext(ctx);
  if (level)
    *level = result->GetFeatureLevel();
  if (device)
    *device = result.Detach();
  return (device || ctx || swap) ? S_OK : S_FALSE;
}
} // namespace
extern "C" __declspec(dllexport) HRESULT WINAPI D3D11CreateDevice(
    IDXGIAdapter *a, D3D_DRIVER_TYPE type, HMODULE sw, UINT flags, const D3D_FEATURE_LEVEL *lv, UINT n,
    UINT sdk, ID3D11Device **dev, D3D_FEATURE_LEVEL *level, ID3D11DeviceContext **ctx) {
  return create(a, type, sw, flags, lv, n, sdk, nullptr, nullptr, dev, level, ctx);
}
extern "C" __declspec(dllexport) HRESULT WINAPI D3D11CreateDeviceAndSwapChain(
    IDXGIAdapter *a, D3D_DRIVER_TYPE type, HMODULE sw, UINT flags, const D3D_FEATURE_LEVEL *lv, UINT n,
    UINT sdk, const DXGI_SWAP_CHAIN_DESC *d, IDXGISwapChain **s, ID3D11Device **dev,
    D3D_FEATURE_LEVEL *level, ID3D11DeviceContext **ctx) {
  return create(a, type, sw, flags, lv, n, sdk, d, s, dev, level, ctx);
}
