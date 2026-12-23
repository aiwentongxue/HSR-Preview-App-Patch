// Standalone D3D11 render test. No game, desktop capture or network required.
#include "metal.hpp"
#include "nvngx.hpp"
using Init = uint32_t(__cdecl *)(uint64_t, const wchar_t *, ID3D11Device *, const void *, unsigned);
using Get = uint32_t(__cdecl *)(NVNGXParameter **);
using Close = uint32_t(__cdecl *)();
using Destroy = uint32_t(__cdecl *)(void *);
#include "d3d11_interfaces.hpp"
using Feat = uint32_t(__cdecl *)(ID3D11DeviceContext *, unsigned, NVNGXParameter *, void **);
using Eval = uint32_t(__cdecl *)(ID3D11DeviceContext *, void *, NVNGXParameter *, void *);
static int exercise(HMODULE mod, ID3D11Device *device, ID3D11DeviceContext *ctx, NVNGXParameter *p) {
  const unsigned w = 640, h = 360, W = 960, H = 540;
  ComPtr<IMTLD3D11ContextExt1> ext;
  if (SUCCEEDED(ctx->QueryInterface(IID_PPV_ARGS(&ext))) && ext) {
    BOOL ok = FALSE;
    HRESULT r = ext->CheckFeatureSupport(MTL_FEATURE_METALFX_TEMPORAL_SCALER, &ok, sizeof(ok));
    printf("dxmt_feature=%08lx temporal=%d\n", r, ok);
  }
  auto create = fn<Feat>(mod, "NVSDK_NGX_D3D11_CreateFeature");
  auto eval = fn<Eval>(mod, "NVSDK_NGX_D3D11_EvaluateFeature");
  auto rel = fn<Destroy>(mod, "NVSDK_NGX_D3D11_ReleaseFeature");
  if (!create || !eval || !rel)
    return 10;
  p->Set("Width", w);
  p->Set("Height", h);
  p->Set("OutWidth", W);
  p->Set("OutHeight", H);
  p->Set("PerfQualityValue", 2);
  p->Set("DLSS.Feature.Create.Flags", 66);
  p->Set("CreationNodeMask", 1u);
  p->Set("VisibilityNodeMask", 1u);
  p->Set("DLSS.Enable.Output.Subrects", 1);
  void *handle = nullptr;
  auto rc = create(ctx, 1, p, &handle);
  printf("feature_result=%08x valid=%d\n", rc, !!handle);
  if (rc != 1 || !handle)
    return 11;
  ComPtr<ID3D11Texture2D> in, out, depth, motion, read;
  auto tex = [&](ComPtr<ID3D11Texture2D> &dst, DXGI_FORMAT format, unsigned wi, unsigned hi,
                 unsigned flags) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = wi;
    desc.Height = hi;
    desc.ArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Usage = flags ? D3D11_USAGE_DEFAULT : D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = flags ? 0 : D3D11_CPU_ACCESS_READ;
    desc.BindFlags = flags;
    return SUCCEEDED(device->CreateTexture2D(&desc, nullptr, dst.GetAddressOf()));
  };
  UINT r = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
  if (!tex(in, DXGI_FORMAT_R8G8B8A8_UNORM, w, h, r) ||
      !tex(out, DXGI_FORMAT_R8G8B8A8_UNORM, W, H, r | D3D11_BIND_UNORDERED_ACCESS) ||
      !tex(depth, DXGI_FORMAT_R32_FLOAT, w, h, r) || !tex(motion, DXGI_FORMAT_R16G16_FLOAT, w, h, r) ||
      !tex(read, DXGI_FORMAT_R8G8B8A8_UNORM, W, H, 0))
    return 12;
  auto clear = [&](ID3D11Texture2D *o, float a, float b, float c) {
    float x[] = {a, b, c, 1};
    ComPtr<ID3D11RenderTargetView> v;
    if (FAILED(device->CreateRenderTargetView(o, nullptr, &v)))
      return false;
    ctx->ClearRenderTargetView(v.Get(), x);
    return true;
  };
  if (!clear(depth.Get(), .5f, 0, 0) || !clear(motion.Get(), 0, 0, 0))
    return 13;
  p->Set("Color", static_cast<ID3D11Resource *>(in.Get()));
  p->Set("Depth", static_cast<ID3D11Resource *>(depth.Get()));
  p->Set("MotionVectors", static_cast<ID3D11Resource *>(motion.Get()));
  p->Set("Output", static_cast<ID3D11Resource *>(out.Get()));
  p->Set("DLSS.Render.Subrect.Dimensions.Width", w);
  p->Set("DLSS.Render.Subrect.Dimensions.Height", h);
  p->Set("MV.Scale.X", 1.0f);
  p->Set("MV.Scale.Y", 1.0f);
  p->Set("Jitter.Offset.X", 0.0f);
  p->Set("Jitter.Offset.Y", 0.0f);
  p->Set("DLSS.Pre.Exposure", 1.0f);
  p->Set("Reset", 1);
  int total = 0;
  for (int i = 0; i < 2; i++) {
    if (!clear(in.Get(), i ? .12f : .8f, .1f, i ? .75f : .1f) || !clear(out.Get(), 0, .9f, 0))
      return 14;
    rc = eval(ctx, handle, p, nullptr);
    printf("evaluate_result=%08x\n", rc);
    if (rc != 1)
      return 15;
    ctx->CopyResource(read.Get(), out.Get());
    ctx->Flush();
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(ctx->Map(read.Get(), 0, D3D11_MAP_READ, 0, &map)))
      return 16;
    unsigned correct = 0;
    for (UINT y = 0; y < H; y++)
      for (UINT x = 0; x < W; x++) {
        auto v = (unsigned char *)map.pData + y * map.RowPitch + x * 4;
        if (v[i * 2] > v[2 - i * 2] + 32 && v[i * 2] > v[1] + 32)
          correct++;
      }
    auto mid = (unsigned char *)map.pData + (H / 2) * map.RowPitch + (W / 2) * 4;
    printf("pixel_result=%d %ux%u -> %ux%u center=%u,%u,%u expected=%u/%u\n", i, w, h, W, H, mid[0],
           mid[1], mid[2], correct, W * H);
    ctx->Unmap(read.Get(), 0);
    total += correct > W * H * .95;
  }
  printf("release_result=%08x\n", rel(handle));
  return total == 2 ? 0 : 17;
}

int main() {
  ComPtr<ID3D11Device> d;
  ComPtr<ID3D11DeviceContext> ctx;
  D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
  HRESULT hr =
      D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                        &level, 1, D3D11_SDK_VERSION, &d, nullptr, &ctx);
  if (FAILED(hr) || !d || !ctx)
    return 1;
  ComPtr<IDXGIDevice> gd;
  ComPtr<IDXGIAdapter> renderer;
  DXGI_ADAPTER_DESC desc{};
  if (FAILED(d.As(&gd)) || FAILED(gd->GetAdapter(&renderer)) || FAILED(renderer->GetDesc(&desc)) ||
      desc.VendorId != 0x10de)
    return 2;
  HMODULE lib = LoadLibraryExW(L"nvngx.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!lib)
    return 3;
  auto init = fn<Init>(lib, "NVSDK_NGX_D3D11_Init");
  auto caps = fn<Get>(lib, "NVSDK_NGX_D3D11_GetCapabilityParameters");
  auto legacy = fn<Get>(lib, "NVSDK_NGX_D3D11_GetParameters");
  auto shutdown = fn<Close>(lib, "NVSDK_NGX_D3D11_Shutdown");
  auto destroy = fn<Destroy>(lib, "NVSDK_NGX_D3D11_DestroyParameters");
  if (!init || !caps || !legacy || !shutdown || !destroy ||
      init(0, L"C:\\windows\\temp", d.Get(), nullptr, 0x14) != 1)
    return 4;
  NVNGXParameter *p = nullptr, *borrowed = nullptr;
  if (caps(nullptr) == NVNGX_RESULT_OK || caps(&p) != 1 || !p || legacy(&borrowed) != 1 || !borrowed ||
      p == borrowed)
    return 5;
  int available = 0;
  if (p->Get("SuperSampling.Available", &available) != NVNGX_RESULT_OK || !available)
    return 6;
  int code = exercise(lib, d.Get(), ctx.Get(), p);
  if (destroy(p) != 1 || shutdown() != 1)
    return 7;
  if (!code)
    puts("temporal_color_readback=passed");
  return code;
}
