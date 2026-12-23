// A standalone Direct3D interoperability check. It does not access any game process.
// The host verifies actual image paths independently from GetModuleFileName.
#define _WIN32_WINNT 0x0a00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dxgi1_6.h>
#include <d3d11.h>
#include <d3d12.h>
#include <wintrust.h>
#include <mscat.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cwchar>

// Public interface identity from
// https://github.com/3Shain/dxmt/blob/main/src/dxgi/dxgi_interfaces.h QueryInterface only. This
// diagnostic never calls DXMT-specific methods.
static const GUID dxmtAdapter = {
    0xacdf3ef1, 0xb33a, 0x4cb6, {0x97, 0xbd, 0x1c, 0x19, 0x74, 0x82, 0x7e, 0x6d}};
template <typename T> T proc(HMODULE m, const char *n) {
  FARPROC p = m ? GetProcAddress(m, n) : nullptr;
  T result = nullptr;
  static_assert(sizeof(p) == sizeof(result));
  std::memcpy(&result, &p, sizeof(p));
  return result;
}
static void hrlog(const char *key, HRESULT hr) {
  std::printf("%s=0x%08lx\n", key, (unsigned long)hr);
}
static void qi(IUnknown *obj, REFIID iid, const char *key) {
  IUnknown *p = nullptr;
  HRESULT hr = obj->QueryInterface(iid, reinterpret_cast<void **>(&p));
  hrlog(key, hr);
  if (p)
    p->Release();
}
static bool catalog(const wchar_t *path, const char *key) {
  HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE | FILE_SHARE_WRITE,
                         nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) {
    std::printf("%s.open_error=%lu\n", key, GetLastError());
    return false;
  }
  HCATADMIN admin = nullptr;
  BYTE digest[64] = {};
  DWORD cb = 0;
  bool ok = CryptCATAdminAcquireContext(&admin, nullptr, 0) &&
            CryptCATAdminCalcHashFromFileHandle(f, &cb, nullptr, 0) && cb > 0 &&
            cb <= sizeof(digest) && CryptCATAdminCalcHashFromFileHandle(f, &cb, digest, 0);
  if (ok) {
    std::printf("%s.digest=", key);
    for (DWORD i = 0; i < cb; i++)
      std::printf("%02x", digest[i]);
    std::puts("");
    HCATINFO h = CryptCATAdminEnumCatalogFromHash(admin, digest, cb, 0, nullptr);
    std::printf("%s.hit=%d\n", key, h != nullptr);
    if (h) {
      CATALOG_INFO info = {};
      info.cbStruct = sizeof(info);
      BOOL got = CryptCATCatalogInfoFromContext(h, &info, 0);
      std::printf("%s.info=%d\n", key, got != FALSE);
      if (got) {
        const wchar_t *n = std::wcsrchr(info.wszCatalogFile, L'\\');
        std::printf("%s.catalog=%ls\n", key, n ? n + 1 : info.wszCatalogFile);
      }
      CryptCATAdminReleaseCatalogContext(admin, h, 0);
    }
  } else
    std::printf("%s.hash_error=%lu\n", key, GetLastError());
  if (admin)
    CryptCATAdminReleaseContext(admin, 0);
  CloseHandle(f);
  return ok;
}
static HRESULT pixel11(ID3D11Device *dev, ID3D11DeviceContext *ctx) {
  D3D11_TEXTURE2D_DESC td = {};
  td.Width = td.Height = 32;
  td.MipLevels = td.ArraySize = td.SampleDesc.Count = 1;
  td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  td.Usage = D3D11_USAGE_DEFAULT;
  td.BindFlags = D3D11_BIND_RENDER_TARGET;
  ID3D11Texture2D *src = nullptr, *dst = nullptr;
  ID3D11RenderTargetView *v = nullptr;
  HRESULT hr = dev->CreateTexture2D(&td, nullptr, &src);
  if (SUCCEEDED(hr))
    hr = dev->CreateRenderTargetView(src, nullptr, &v);
  td.Usage = D3D11_USAGE_STAGING;
  td.BindFlags = 0;
  td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  if (SUCCEEDED(hr))
    hr = dev->CreateTexture2D(&td, nullptr, &dst);
  if (SUCCEEDED(hr)) {
    const FLOAT color[] = {1.0f, 0.0f, 1.0f, 1.0f};
    ctx->ClearRenderTargetView(v, color);
    ctx->CopyResource(dst, src);
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    hr = ctx->Map(dst, 0, D3D11_MAP_READ, 0, &mapped);
    if (SUCCEEDED(hr)) {
      bool good = true;
      for (unsigned row = 0; row < 32; row++) {
        const auto *pixels = (const uint32_t *)((const BYTE *)mapped.pData + row * mapped.RowPitch);
        for (unsigned x = 0; x < 32; x++)
          good = good && pixels[x] == 0xffff00ffu;
      }
      ctx->Unmap(dst, 0);
      std::printf("rgba_pixels_verified=%d\n", good ? 1024 : 0);
      if (!good)
        hr = E_FAIL;
    }
  }
  if (v)
    v->Release();
  if (dst)
    dst->Release();
  if (src)
    src->Release();
  return hr;
}
static HRESULT transfer12(ID3D12Device *d) {
  ID3D12CommandQueue *queue = nullptr;
  ID3D12CommandAllocator *alloc = nullptr;
  ID3D12GraphicsCommandList *list = nullptr;
  ID3D12Fence *fence = nullptr;
  ID3D12Resource *src = nullptr, *dst = nullptr;
  D3D12_COMMAND_QUEUE_DESC q = {};
  q.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
  HRESULT hr = d->CreateCommandQueue(&q, IID_PPV_ARGS(&queue));
  if (SUCCEEDED(hr))
    hr = d->CreateCommandAllocator(q.Type, IID_PPV_ARGS(&alloc));
  if (SUCCEEDED(hr))
    hr = d->CreateCommandList(0, q.Type, alloc, nullptr, IID_PPV_ARGS(&list));
  if (SUCCEEDED(hr))
    hr = d->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence));
  D3D12_RESOURCE_DESC r = {};
  r.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
  r.Width = 4096;
  r.Height = r.DepthOrArraySize = r.MipLevels = r.SampleDesc.Count = 1;
  r.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  D3D12_HEAP_PROPERTIES heap = {};
  heap.CreationNodeMask = heap.VisibleNodeMask = 1;
  heap.Type = D3D12_HEAP_TYPE_UPLOAD;
  if (SUCCEEDED(hr))
    hr = d->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &r,
                                    D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&src));
  heap.Type = D3D12_HEAP_TYPE_READBACK;
  if (SUCCEEDED(hr))
    hr = d->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_COPY_DEST,
                                    nullptr, IID_PPV_ARGS(&dst));
  void *data = nullptr;
  D3D12_RANGE empty = {0, 0};
  if (SUCCEEDED(hr))
    hr = src->Map(0, &empty, &data);
  if (SUCCEEDED(hr)) {
    for (unsigned i = 0; i < 4096; i++)
      ((BYTE *)data)[i] = (BYTE)(23 * i + 7);
    src->Unmap(0, nullptr);
    list->CopyBufferRegion(dst, 0, src, 0, 4096);
    hr = list->Close();
  }
  if (SUCCEEDED(hr)) {
    ID3D12CommandList *cmds[] = {list};
    queue->ExecuteCommandLists(1, cmds);
    hr = queue->Signal(fence, 1);
  }
  if (SUCCEEDED(hr)) {
    for (int i = 0; i < 500 && fence->GetCompletedValue() < 1; i++)
      Sleep(10);
    if (fence->GetCompletedValue() != 1)
      hr = E_FAIL;
  }
  if (SUCCEEDED(hr))
    hr = dst->Map(0, nullptr, &data);
  if (SUCCEEDED(hr)) {
    bool good = true;
    for (unsigned i = 0; i < 4096; i++)
      good = good && ((BYTE *)data)[i] == (BYTE)(23 * i + 7);
    std::printf("d3d12_bytes_verified=%d\n", good ? 4096 : 0);
    dst->Unmap(0, &empty);
    if (!good)
      hr = E_FAIL;
  }
  if (src)
    src->Release();
  if (dst)
    dst->Release();
  if (fence)
    fence->Release();
  if (list)
    list->Release();
  if (alloc)
    alloc->Release();
  if (queue)
    queue->Release();
  return hr;
}
int wmain(int argc, wchar_t **argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  if (argc != 4) {
    std::fputs("Usage: graphics-probe.exe 11|12 default|adapter|direct|warp <mapped DXGI file>\\n",
               stderr);
    return 64;
  }
  const bool d12 = !std::wcscmp(argv[1], L"12"),
             explicit_adapter = !std::wcscmp(argv[2], L"adapter");
  const bool direct = !std::wcscmp(argv[2], L"direct"), warp = !std::wcscmp(argv[2], L"warp");
  if ((!d12 && std::wcscmp(argv[1], L"11")) ||
      (!explicit_adapter && !direct && !warp && std::wcscmp(argv[2], L"default")) || (d12 && warp))
    return 64;
  HMODULE g = LoadLibraryW(L"dxgi.dll");
  if (!g)
    return 2;
  wchar_t path[1024] = {};
  if (!GetModuleFileNameW(g, path, 1024))
    return 3;
  if (!catalog(path, "wine_path") || !catalog(argv[3], "image"))
    return 4;
  auto create = proc<decltype(&CreateDXGIFactory1)>(g, "CreateDXGIFactory1");
  if (!create)
    return 5;
  std::printf("factory2_export=%d\n", GetProcAddress(g, "CreateDXGIFactory2") != nullptr);
  IDXGIFactory1 *fac = nullptr;
  IDXGIAdapter1 *a = nullptr;
  HRESULT hr = E_FAIL;
  if (!direct) {
    hr = create(IID_PPV_ARGS(&fac));
    hrlog("factory1", hr);
    if (FAILED(hr) || !fac)
      return 6;
    qi(fac, __uuidof(IDXGIFactory2), "factory2");
    qi(fac, __uuidof(IDXGIFactory4), "factory4");
    hr = fac->EnumAdapters1(0, &a);
    hrlog("enum_adapter", hr);
    if (FAILED(hr) || !a)
      return 7;
    DXGI_ADAPTER_DESC1 desc = {};
    if (SUCCEEDED(a->GetDesc1(&desc)))
      std::printf("vendor=%04x\nadapter_flags=%u\n", desc.VendorId, desc.Flags);
    qi(a, __uuidof(IDXGIAdapter4), "adapter4");
    qi(a, dxmtAdapter, "dxmt_adapter");
  }
  HMODULE gfx = LoadLibraryW(d12 ? L"d3d12.dll" : L"d3d11.dll");
  if (!gfx) {
    std::printf("load_error=%lu\n", GetLastError());
    return 8;
  }
  Sleep(1250);
  if (!d12) {
    auto fn = proc<decltype(&D3D11CreateDevice)>(gfx, "D3D11CreateDevice");
    if (!fn)
      return 9;
    D3D_FEATURE_LEVEL level = {};
    ID3D11Device *d = nullptr;
    ID3D11DeviceContext *ctx = nullptr;
    std::puts("request=d3d11");
    hr = fn(explicit_adapter ? a : nullptr,
            explicit_adapter ? D3D_DRIVER_TYPE_UNKNOWN
                             : (warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE),
            nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, &level, &ctx);
    hrlog("create", hr);
    if (SUCCEEDED(hr) && d && ctx) {
      std::printf("level=0x%04x\n", level);
      hr = pixel11(d, ctx);
      hrlog("work", hr);
      Sleep(900); // Keep the device alive for the separate module inventory.
    }
    if (ctx)
      ctx->Release();
    if (d)
      d->Release();
  } else {
    auto fn = proc<decltype(&D3D12CreateDevice)>(gfx, "D3D12CreateDevice");
    if (!fn)
      return 9;
    ID3D12Device *d = nullptr;
    std::puts("request=d3d12");
    hr = fn(explicit_adapter ? a : nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&d));
    hrlog("create", hr);
    if (SUCCEEDED(hr) && d) {
      hr = transfer12(d);
      hrlog("work", hr);
      d->Release();
    }
  }
  Sleep(520);
  if (a)
    a->Release();
  if (fac)
    fac->Release();
  return SUCCEEDED(hr) ? 0 : 10;
}
