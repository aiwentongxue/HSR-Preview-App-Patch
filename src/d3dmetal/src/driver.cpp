#include "device.hpp"
#include "render_adapter.hpp"
#include "swap.hpp"
namespace {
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
  DXGI_ADAPTER_DESC orig{};
  if (FAILED(selected->GetDesc(&orig)) || orig.VendorId != 0x106b)
    return DXGI_ERROR_UNSUPPORTED;
  ComPtr<IDXGIAdapter1> other;
  if (factory->EnumAdapters1(1, &other) != DXGI_ERROR_NOT_FOUND)
    return DXGI_ERROR_UNSUPPORTED;
  DeviceRequest req{};
  req.flags = flags;
  req.levels = lv;
  req.count = n;
  req.sdk = sdk;
  GUID factory_id = __uuidof(IDXGIFactory2);
  std::memcpy(&req.factory_iid, &factory_id, sizeof(factory_id));
  hr = provider().request(BUILD_DEVICE, req);
  report("[D3DMAdapter] device=%08lx vendor=%x flags=%x level=%x\n", hr, orig.VendorId, flags,
         req.level);
  if (FAILED(hr))
    return hr;
  if (!req.device)
    return E_UNEXPECTED;
  ComPtr<ID3D11Device> real;
  real.Attach(static_cast<ID3D11Device *>(req.device));
  // Unity checks the D3D renderer when deciding whether to initialize NGX.
  // Keep the original display adapter and factory for all native operations.
  wchar_t dlss[3] = {};
  if (req.vendor == 0x10de && req.device_id &&
      GetEnvironmentVariableW(L"D3DM_ENABLE_METALFX", dlss, 3) == 1 && dlss[0] == L'1') {
    ComPtr<IDXGIAdapter1> orig1;
    if (FAILED(selected.As(&orig1)))
      return E_NOINTERFACE;
    ComPtr<IDXGIAdapter> renderer;
    renderer.Attach(new (std::nothrow) RenderAdapter(orig1.Get(), req.vendor, req.device_id));
    if (!renderer)
      return E_OUTOFMEMORY;
    selected = renderer;
    report("[D3DMAdapter] MetalFX renderer=%04x:%04x\n", req.vendor, req.device_id);
  }
  ComPtr<Device> result;
  result.Attach(new (std::nothrow) Device(real.Get(), selected.Get(), factory.Get()));
  if (!result)
    return E_OUTOFMEMORY;
  hr = result->bind();
  if (FAILED(hr))
    return hr;
  if (swap) {
    auto spec = *desc;
    hr = result->legacy(&spec, swap);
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
