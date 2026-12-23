// D3D11 presentation timing. No game input or content.
// Skip the first 30 frames and measure CPU time per loop including Present.
#include "metal.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <d3dcompiler.h>
#define CHECK(x)                                                                                        \
  do {                                                                                                  \
    HRESULT state = (x);                                                                                \
    if (FAILED(state)) {                                                                                \
      printf("failure line=%d hr=%08lx\n", __LINE__, state);                                            \
      return 1;                                                                                         \
    }                                                                                                   \
  } while (0)
static const char program[] = R"(
struct Output {float4 pos : SV_POSITION;float2 uv : TEXCOORD0;};
Output vs(uint id: SV_VertexID) {
  Output o;
  float2 uv=float2((id<<1)&2,id&2);
  o.pos=float4(uv.x*2-1,1-uv.y*2,0.5,1);o.uv=uv;return o;
}
float4 ps(Output i):SV_TARGET {
  float2 t=i.uv;
  float a=t.x * (1-t.y);
  float3 c=float3(0.18+t.x*0.35,0.23+t.y*0.4,0.3+a*0.55);
  float3 f=float3(0.85,0.65,0.95);
  [unroll] for(int k=0;k<6;++k) {
    c=lerp(c,saturate(c.yzx*f+c.zxy*(0.6-c)),0.32);
  }
  return float4(c,0.5);
})";
static HRESULT shader(const char *entry, const char *profile, ID3DBlob **target) {
  ComPtr<ID3DBlob> errors;
  HRESULT hr = D3DCompile(program, strlen(program), "probe", nullptr, nullptr, entry, profile,
                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, target, &errors);
  if (FAILED(hr) && errors)
    printf("%s\n", (char *)errors->GetBufferPointer());
  return hr;
}
int main(int argc, char **argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  ComPtr<IDXGIFactory1> factory;
  ComPtr<IDXGIAdapter1> card;
  CHECK(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
  CHECK(factory->EnumAdapters1(0, &card));
  D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0}, used{};
  ComPtr<ID3D11Device> d;
  ComPtr<ID3D11DeviceContext> c;
  CHECK(D3D11CreateDevice(card.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                          levels, 2, 7, &d, &used, &c));
  if (used != levels[0])
    return 3;
  printf("feature_level=%x\n", used);
  Sleep(450); // Record loaded provider modules before timing.
  ComPtr<ID3DBlob> vs, ps;
  CHECK(shader("vs", "vs_5_0", &vs));
  CHECK(shader("ps", "ps_5_0", &ps));
  ComPtr<ID3D11VertexShader> vertex;
  ComPtr<ID3D11PixelShader> pixel;
  CHECK(d->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vertex));
  CHECK(d->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &pixel));
  D3D11_BLEND_DESC blend{};
  auto &b = blend.RenderTarget[0];
  b.BlendEnable = TRUE;
  b.SrcBlend = D3D11_BLEND_SRC_ALPHA;
  b.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
  b.BlendOp = D3D11_BLEND_OP_ADD;
  b.SrcBlendAlpha = D3D11_BLEND_ZERO;
  b.DestBlendAlpha = D3D11_BLEND_ONE;
  b.BlendOpAlpha = D3D11_BLEND_OP_ADD;
  b.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
  ComPtr<ID3D11BlendState> alpha;
  CHECK(d->CreateBlendState(&blend, &alpha));
  c->OMSetBlendState(alpha.Get(), nullptr, 0xffffffff);
  c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  c->VSSetShader(vertex.Get(), nullptr, 0);
  c->PSSetShader(pixel.Get(), nullptr, 0);
  unsigned w = argc > 1 ? atoi(argv[1]) : 5120, h = argc > 2 ? atoi(argv[2]) : 2880;
  int passes = argc > 3 ? atoi(argv[3]) : 4;
  UINT sync = argc > 4 ? atoi(argv[4]) : 1;
  int it = argc > 5 ? atoi(argv[5]) : 300;
  HWND win = CreateWindowExW(WS_EX_NOACTIVATE, L"STATIC", L"Metal swap timing", WS_OVERLAPPEDWINDOW, 120,
                             120, 512, 288, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
  if (!win)
    return 12;
  if (argc > 6)
    ShowWindow(win, SW_SHOWNOACTIVATE);
  ComPtr<IDXGISwapChain> sw;
  DXGI_SWAP_CHAIN_DESC desc{};
  desc.BufferDesc.Width = w;
  desc.BufferDesc.Height = h;
  desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  desc.BufferCount = 1;
  desc.SampleDesc.Count = 1;
  desc.Windowed = TRUE;
  desc.OutputWindow = win;
  desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  CHECK(factory->CreateSwapChain(d.Get(), &desc, &sw));
  ComPtr<ID3D11Texture2D> tex;
  CHECK(sw->GetBuffer(0, IID_PPV_ARGS(&tex)));
  ComPtr<ID3D11RenderTargetView> target;
  CHECK(d->CreateRenderTargetView(tex.Get(), nullptr, &target));
  D3D11_VIEWPORT viewport = {0, 0, float(w), float(h), 0, 1};
  c->RSSetViewports(1, &viewport);
  c->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
  LARGE_INTEGER hz{}, start{}, last{};
  QueryPerformanceFrequency(&hz);
  printf("screen=%ux%u passes=%d sync=%u frames=%d\n", w, h, passes, sync, it);
  for (int f = -30; f < it; f++) {
    if (f == 0)
      QueryPerformanceCounter(&start);
    MSG m{};
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
    if (!IsWindow(win))
      return 14;
    float clear[] = {float((f + 30) % 8) * .02f, .08f, .11f, 1};
    c->ClearRenderTargetView(target.Get(), clear);
    for (int i = 0; i < passes; i++)
      c->Draw(3, 0);
    auto hr = sw->Present(sync, 0);
    if (hr != S_OK) {
      printf("present=0x%08lx\n", hr);
      return 15;
    }
    if (f >= 0 && ((f + 1) % 60 == 0 || f == it - 1)) {
      QueryPerformanceCounter(&last);
      printf("at=%d rate=%.3f\n", f + 1,
             (f + 1) * double(hz.QuadPart) / (last.QuadPart - start.QuadPart));
    }
  }
  c->ClearState();
  c->Flush();
  CHECK(d->GetDeviceRemovedReason());
  target.Reset();
  tex.Reset();
  sw.Reset();
  DestroyWindow(win);
  puts("complete=1");
  return 0;
}
