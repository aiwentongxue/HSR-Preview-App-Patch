#include "metal.hpp"
#define CHECK(call)                                                                                     \
  do {                                                                                                  \
    HRESULT r = (call);                                                                                 \
    if (FAILED(r)) {                                                                                    \
      std::printf("error_line=%d hr=%08lx\n", __LINE__, r);                                             \
      return 1;                                                                                         \
    }                                                                                                   \
  } while (0)
int main(int argc, char **argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  HWND w = CreateWindowExW(WS_EX_NOACTIVATE, L"STATIC", L"D3DMetal 4 display check", WS_OVERLAPPEDWINDOW,
                           120, 120, 510, 300, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
  if (!w)
    return 2;
  if (argc < 3 || strcmp(argv[2], "hidden"))
    ShowWindow(w, SW_SHOWNOACTIVATE);
  ComPtr<ID3D11Device> dev;
  ComPtr<ID3D11DeviceContext> ctx;
  ComPtr<IDXGISwapChain> swap;
  D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
  D3D_FEATURE_LEVEL level{};
  DXGI_SWAP_CHAIN_DESC d{};
  d.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  d.SampleDesc.Count = 1;
  d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  d.BufferCount = 2;
  d.OutputWindow = w;
  d.Windowed = TRUE;
  d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
  if (argc > 1 && strcmp(argv[1], "both") == 0) {
    CHECK(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2, 7, &d,
                                        &swap, &dev, &level, &ctx));
  } else {
    ComPtr<IDXGIFactory1> f;
    CHECK(CreateDXGIFactory1(IID_PPV_ARGS(&f)));
    ComPtr<IDXGIAdapter1> a;
    CHECK(f->EnumAdapters1(0, &a));
    CHECK(D3D11CreateDevice(a.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                            levels, 2, 7, &dev, &level, &ctx));
    ComPtr<IDXGIDevice> dx;
    CHECK(dev.As(&dx));
    ComPtr<IDXGIAdapter> active;
    CHECK(dx->GetAdapter(&active));
    ComPtr<IDXGIFactory2> parent;
    CHECK(active->GetParent(IID_PPV_ARGS(&parent)));
    if (argc > 1 && (strcmp(argv[1], "modern") == 0 || strcmp(argv[1], "original-hwnd") == 0)) {
      ComPtr<IDXGISwapChain1> sw;
      DXGI_SWAP_CHAIN_DESC1 cfg{};
      cfg.Format = d.BufferDesc.Format;
      cfg.SampleDesc.Count = 1;
      cfg.BufferUsage = d.BufferUsage;
      cfg.BufferCount = 2;
      cfg.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
      if (strcmp(argv[1], "original-hwnd") == 0) {
        CHECK(f.As(&parent));
        cfg.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
      }
      CHECK(parent->CreateSwapChainForHwnd(dev.Get(), w, &cfg, nullptr, nullptr, &sw));
      CHECK(sw.As(&swap));
    } else if (argc > 1 && strcmp(argv[1], "original") == 0) {
      CHECK(f->CreateSwapChain(dev.Get(), &d, &swap));
    } else
      CHECK(parent->CreateSwapChain(dev.Get(), &d, &swap));
  }
  printf("level=%04x\n", level);
  for (int stage = 0; stage < 2; stage++) {
    if (stage) {
      ctx->ClearState();
      ctx->Flush();
      CHECK(swap->ResizeBuffers(2, 400, 240, DXGI_FORMAT_UNKNOWN, 0));
    }
    ComPtr<ID3D11Texture2D> buf;
    CHECK(swap->GetBuffer(0, IID_PPV_ARGS(&buf)));
    D3D11_TEXTURE2D_DESC spec{};
    buf->GetDesc(&spec);
    printf("stage=%d size=%ux%u\n", stage, spec.Width, spec.Height);
    ComPtr<ID3D11RenderTargetView> rtv;
    CHECK(dev->CreateRenderTargetView(buf.Get(), nullptr, &rtv));
    spec.Usage = D3D11_USAGE_STAGING;
    spec.BindFlags = spec.MiscFlags = 0;
    spec.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> read;
    CHECK(dev->CreateTexture2D(&spec, nullptr, &read));
    for (int i = 0; i < 36; i++) {
      MSG m{};
      while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
      }
      if (!IsWindow(w))
        return 4;
      FLOAT rgba[] = {0.067f, 0.16f + 0.004f * (stage * 36 + i), 0.44f + 0.003f * i, 1.f};
      ctx->ClearRenderTargetView(rtv.Get(), rgba);
      if (i == 35) {
        ctx->CopyResource(read.Get(), buf.Get());
        D3D11_MAPPED_SUBRESOURCE pixels{};
        CHECK(ctx->Map(read.Get(), 0, D3D11_MAP_READ, 0, &pixels));
        unsigned ok = 0;
        for (UINT y = 0; y < spec.Height; y++)
          for (UINT x = 0; x < spec.Width; x++) {
            BYTE *p = static_cast<BYTE *>(pixels.pData) + y * pixels.RowPitch + 4 * x;
            if (abs(int(p[0]) - int(255 * rgba[0])) <= 1 && abs(int(p[1]) - int(255 * rgba[1])) <= 1 &&
                abs(int(p[2]) - int(255 * rgba[2])) <= 1 && p[3] == 255)
              ok++;
          }
        ctx->Unmap(read.Get(), 0);
        printf("backbuffer_pixels_verified=%u/%u\n", ok, spec.Width * spec.Height);
        if (ok != spec.Width * spec.Height || !ok)
          return 5;
      }
      CHECK(swap->Present(1, 0));
      Sleep(29);
    }
  }
  UINT count = 0;
  ULONGLONG until = GetTickCount64() + 5000;
  while (count < 72 && GetTickCount64() < until) {
    CHECK(swap->GetLastPresentCount(&count));
    if (count < 72)
      Sleep(5);
  }
  if (count != 72) {
    printf("submitted=%u\n", count);
    return 7;
  }
  CHECK(swap->Present(0, DXGI_PRESENT_TEST));
  UINT after = 0;
  CHECK(swap->GetLastPresentCount(&after));
  if (after != count)
    return 8;
  ComPtr<ID3D11Device> owner;
  CHECK(swap->GetDevice(IID_PPV_ARGS(&owner)));
  if (owner.Get() != dev.Get())
    return 9;
  owner.Reset();
  printf("frames=%u\n", count);
  CHECK(dev->GetDeviceRemovedReason());
  swap.Reset();
  ctx.Reset();
  dev.Reset();
  DestroyWindow(w);
  return 0;
}
