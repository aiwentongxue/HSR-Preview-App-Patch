// Each pass opens two D3D11 devices on one real enumerated adapter. One device
// must keep working after the other is gone. All passes are windowless.
#include "metal.hpp"
#define CHECK(what)                                                                                     \
  do {                                                                                                  \
    HRESULT hr_ = (what);                                                                               \
    if (FAILED(hr_)) {                                                                                  \
      std::printf("failure line=%d hr=%08lx\n", __LINE__, hr_);                                         \
      return 1;                                                                                         \
    }                                                                                                   \
  } while (0)
static void *dispatch(IDXGIFactory1 *f) {
  void *p{};
  std::memcpy(&p, f, sizeof(p));
  return p;
}
static HRESULT verify(ID3D11Device *d) {
  ComPtr<ID3D11DeviceContext> c;
  d->GetImmediateContext(&c);
  if (!c)
    return E_FAIL;
  D3D11_TEXTURE2D_DESC spec{};
  spec.Width = 96;
  spec.Height = 54;
  spec.ArraySize = spec.SampleDesc.Count = spec.MipLevels = 1;
  spec.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  spec.BindFlags = D3D11_BIND_RENDER_TARGET;
  ComPtr<ID3D11Texture2D> a, b;
  ComPtr<ID3D11RenderTargetView> rt;
  HRESULT hr = d->CreateTexture2D(&spec, nullptr, &a);
  if (FAILED(hr))
    return hr;
  hr = d->CreateRenderTargetView(a.Get(), nullptr, &rt);
  if (FAILED(hr))
    return hr;
  spec.Usage = D3D11_USAGE_STAGING;
  spec.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  spec.BindFlags = 0;
  hr = d->CreateTexture2D(&spec, nullptr, &b);
  if (FAILED(hr))
    return hr;
  FLOAT rgba[] = {0.f, 1.f, 1.f, 1.f};
  c->ClearRenderTargetView(rt.Get(), rgba);
  c->CopyResource(b.Get(), a.Get());
  D3D11_MAPPED_SUBRESOURCE mapped{};
  hr = c->Map(b.Get(), 0, D3D11_MAP_READ, 0, &mapped);
  if (FAILED(hr))
    return hr;
  for (UINT y = 0; y < spec.Height; y++) {
    const auto *p = (const DWORD *)((const BYTE *)mapped.pData + y * mapped.RowPitch);
    for (UINT x = 0; x < spec.Width; x++)
      if (p[x] != 0xffffff00u)
        hr = E_FAIL;
  }
  c->Unmap(b.Get(), 0);
  c->ClearState();
  c->Flush();
  return FAILED(hr) ? hr : d->GetDeviceRemovedReason();
}
int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  ComPtr<ID3D11Device> test;
  D3D_FEATURE_LEVEL lv[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
  auto hr =
      D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, lv, 2, 7, &test, nullptr, nullptr);
  if (SUCCEEDED(hr) || test)
    return 2;
  puts("warp_rejected=1");
  for (int batch = 0; batch < 4; batch++) {
    ComPtr<IDXGIFactory1> factory;
    CHECK(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
    ComPtr<IDXGIAdapter1> a;
    CHECK(factory->EnumAdapters1(0, &a));
    void *initial = dispatch(factory.Get());
    for (int i = 0; i < 4; i++) {
      ComPtr<ID3D11Device> d[2];
      for (unsigned j = 0; j < 2; j++) {
        CHECK(D3D11CreateDevice(a.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, j ? 0x820 : 0x20, lv + j,
                                2 - j, 7, &d[j], nullptr, nullptr));
        if (!d[j] || d[j]->GetFeatureLevel() != lv[j])
          return 3;
      }
      void *active = dispatch(factory.Get());
      if (active == initial)
        return 4;
      unsigned first = (i + batch) & 1;
      d[first].Reset();
      if (dispatch(factory.Get()) != active)
        return 5;
      CHECK(verify(d[1 - first].Get()));
      d[1 - first].Reset();
      if (dispatch(factory.Get()) != initial) {
        puts("factory_not_restored");
        return 6;
      }
      printf("pair=%d first=%s remaining_pixels=5184 restored=1\n", 4 * batch + i,
             first ? "video" : "render");
    }
  }
  puts("pairs_passed=16");
  return 0;
}
