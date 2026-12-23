#pragma once
#include "device.hpp"
// A D3D11 window chain using three GPU-only images. The game renders on its
// ordinary immediate context. A worker waits for its timeline fence before
// presenting each image. The producer waits only to reuse an outstanding slot.
class Swap final : public IDXGISwapChain1 {
  LONG refs = 1;
  ComPtr<Device> dev;
  ComPtr<ID3D11DeviceContext> context;
  ComPtr<ID3D11Texture2D> target;
  ComPtr<ID3D11DeviceContext4> queue;
  ComPtr<ID3D11Fence> fence;
  struct Slot {
    ComPtr<ID3D11Texture2D> texture;
    HANDLE ready = nullptr;
    UINT sync = 0;
    bool submitted = false;
    uint64_t value = 0;
    LONGLONG entered = 0;
  } slots[3];
  HANDLE work = nullptr, worker = nullptr;
  LONG stopping = 0, fault = S_OK, serial = 0;
  uint64_t issued = 0;
  UINT pending = 1;
  bool trace = false;
  LARGE_INTEGER frequency{};
  using Delay = NTSTATUS(WINAPI *)(BOOLEAN, PLARGE_INTEGER);
  Delay delay = nullptr;
  static LONGLONG ticks() {
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return now.QuadPart;
  }
  static DWORD WINAPI pump(void *p) { return static_cast<Swap *>(p)->run(); }
  DWORD run() {
    uint64_t next = 0;
    double wait = 0, encode = 0, drawable = 0;
    while (WaitForSingleObject(work, INFINITE) == WAIT_OBJECT_0) {
      if (InterlockedCompareExchange(&stopping, 0, 0))
        break;
      const UINT i = UINT(next % 3);
      auto &s = slots[i];
      HRESULT status = InterlockedCompareExchange(&fault, 0, 0);
      if (SUCCEEDED(status)) {
        auto start = ticks();
        for (;;) {
          uint64_t value = fence->GetCompletedValue();
          if (value == UINT64_MAX) {
            status = DXGI_ERROR_DEVICE_REMOVED;
            break;
          }
          if (value >= s.value)
            break;
          if (ticks() - start > frequency.QuadPart * 8) {
            status = DXGI_ERROR_DEVICE_HUNG;
            break;
          }
          LARGE_INTEGER nap{};
          nap.QuadPart = -2500; // 250 us, no busy wait.
          if (delay)
            delay(FALSE, &nap);
          else
            Sleep(1);
        }
        auto signalled = ticks();
        if (SUCCEEDED(status)) {
          DisplayRequest frame = req;
          frame.slot = i;
          frame.sync = s.sync;
          if (req.flags & 1)
            frame.elapsed_ns = uint64_t(1.e9 * (signalled - s.entered) / frequency.QuadPart);
          status = provider().request(SUBMIT_FRAME, frame);
          if (status == S_OK)
            InterlockedExchange(&serial, frame.serial);
          if (frame.serial == 1 || FAILED(status))
            report("[D3DMAdapter] shared present count=%u sync=%u hr=%08lx\n", frame.serial, frame.sync,
                   status);
          if (trace) {
            wait += signalled - start;
            encode += ticks() - signalled;
            drawable += frame.drawable_ns;
            if (next % 120 == 119) {
              double t = 1000. / frequency.QuadPart / 120;
              report("[timing] frame=%u fence=%.3f present=%.3f drawable=%.3f\n", frame.serial, wait * t,
                     encode * t, drawable / 1.e6 / 120);
              wait = encode = drawable = 0;
            }
          }
        }
        if (FAILED(status))
          InterlockedExchange(&fault, status);
      }
      next++;
      SetEvent(s.ready);
    }
    return 0;
  }
  HRESULT start() {
    wchar_t value[3]{};
    trace = GetEnvironmentVariableW(L"D3DM_ADAPTER_TRACE", value, 3) == 1 && value[0] == L'1';
    QueryPerformanceFrequency(&frequency);
    delay = fn<Delay>(GetModuleHandleW(L"ntdll.dll"), "NtDelayExecution");
    HRESULT hr = context.As(&queue);
    if (FAILED(hr))
      return hr;
    ComPtr<ID3D11Device5> d5;
    hr = dev.As(&d5);
    if (FAILED(hr))
      return hr;
    hr = d5->CreateFence(0, D3D11_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence));
    if (FAILED(hr) || !fence)
      return FAILED(hr) ? hr : E_FAIL;
    for (auto &s : slots) {
      s.ready = CreateEventW(nullptr, TRUE, TRUE, nullptr);
      if (!s.ready)
        return HRESULT_FROM_WIN32(GetLastError());
    }
    work = CreateSemaphoreW(nullptr, 0, 4, nullptr);
    if (!work)
      return HRESULT_FROM_WIN32(GetLastError());
    worker = CreateThread(nullptr, 0, pump, this, 0, nullptr);
    if (!worker)
      return HRESULT_FROM_WIN32(GetLastError());
    return S_OK;
  }
  HRESULT waitSubmitted(UINT i) {
    auto &s = slots[i];
    if (!s.submitted)
      return S_OK;
    HANDLE handles[] = {s.ready, worker};
    DWORD state = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
    return state == WAIT_OBJECT_0 ? HRESULT(InterlockedCompareExchange(&fault, 0, 0))
                                  : DXGI_ERROR_DEVICE_REMOVED;
  }
  HRESULT retire(UINT i) {
    auto &s = slots[i];
    if (!s.submitted)
      return S_OK;
    HRESULT hr = waitSubmitted(i);
    DisplayRequest r = req;
    r.slot = i;
    auto result = provider().request(RETIRE_SLOT, r);
    s.submitted = false;
    return FAILED(hr) ? hr : result;
  }
  void drain() {
    for (UINT i = 0; i < 3; i++)
      retire(i);
    if (req.token)
      provider().request(DRAIN, req);
  }
  void stop() {
    drain();
    if (worker) {
      InterlockedExchange(&stopping, 1);
      ReleaseSemaphore(work, 1, nullptr);
      WaitForSingleObject(worker, INFINITE);
      CloseHandle(worker);
    }
    if (work)
      CloseHandle(work);
    for (auto &s : slots)
      if (s.ready)
        CloseHandle(s.ready);
  }

  ComPtr<ID3D11Buffer> metadata;
  ComPtr<IDXGIOutput> restrictOutput;
  DXGI_SWAP_CHAIN_DESC1 spec{};
  DXGI_SWAP_CHAIN_FULLSCREEN_DESC fs{};
  DXGI_RGBA background{};
  HWND hwnd{};
  DisplayRequest req{};
  CRITICAL_SECTION lock;
  struct Guard {
    CRITICAL_SECTION &cs;
    explicit Guard(CRITICAL_SECTION &c) : cs(c) { EnterCriticalSection(&cs); }
    ~Guard() { LeaveCriticalSection(&cs); }
  };
  ~Swap() {
    stop();
    if (req.token)
      provider().request(CLOSE_DISPLAY, req);
    DeleteCriticalSection(&lock);
  }
  HRESULT allocate(DXGI_SWAP_CHAIN_DESC1 d) {
    RECT rect{};
    if (!GetClientRect(hwnd, &rect))
      return DXGI_ERROR_INVALID_CALL;
    if (!d.Width)
      d.Width = rect.right > 0 ? UINT(rect.right) : 1;
    if (!d.Height)
      d.Height = rect.bottom > 0 ? UINT(rect.bottom) : 1;
    if (d.Width > 16384 || d.Height > 16384 || d.BufferCount < 1 || d.BufferCount > 16 ||
        d.SampleDesc.Count != 1 || d.SampleDesc.Quality || d.Stereo)
      return DXGI_ERROR_UNSUPPORTED;
    switch (d.Format) {
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
    case DXGI_FORMAT_R10G10B10A2_UNORM:
      break;
    default:
      return DXGI_ERROR_UNSUPPORTED;
    }
    D3D11_TEXTURE2D_DESC tex{};
    tex.Width = d.Width;
    tex.Height = d.Height;
    tex.SampleDesc = d.SampleDesc;
    tex.ArraySize = tex.MipLevels = 1;
    tex.Format = d.Format;
    tex.Usage = D3D11_USAGE_DEFAULT;
    tex.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (d.BufferUsage & DXGI_USAGE_SHADER_INPUT)
      tex.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
    if (d.BufferUsage & DXGI_USAGE_UNORDERED_ACCESS)
      tex.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
    ComPtr<ID3D11Texture2D> color, images[3];
    HRESULT hr = dev->CreateTexture2D(&tex, nullptr, &color);
    if (FAILED(hr))
      return hr;
    tex.Usage = D3D11_USAGE_DEFAULT;
    tex.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    tex.MiscFlags = D3D11_RESOURCE_MISC_SHARED;
    for (UINT i = 0; i < 3; i++) {
      hr = dev->CreateTexture2D(&tex, nullptr, &images[i]);
      if (FAILED(hr))
        return hr;
    }
    drain();
    req.window = hwnd;
    req.width = d.Width;
    req.height = d.Height;
    req.format = d.Format;
    if (!req.token)
      hr = provider().request(OPEN_DISPLAY, req);
    if (FAILED(hr))
      return hr;
    for (UINT i = 0; i < 3; i++) {
      DisplayRequest image = req;
      image.slot = i;
      // IDXGIResource is a native object here. Transfer its QI reference to
      // the Apple-side importer, which calls GetSharedHandle and Release.
      hr = images[i]->QueryInterface(__uuidof(IDXGIResource), &image.resource);
      if (SUCCEEDED(hr))
        hr = provider().request(IMPORT_IMAGE, image);
      if (FAILED(hr)) {
        InterlockedExchange(&fault, hr);
        return hr;
      }
      slots[i].texture.Swap(images[i]);
    }
    target.Swap(color);
    spec = d;
    report("[D3DMAdapter] backbuffer %ux%u buffers=%u format=%u effect=%u hr=%08lx\n", d.Width, d.Height,
           d.BufferCount, d.Format, d.SwapEffect, hr);
    return hr;
  }

public:
  Swap(Device *d, HWND w) : dev(d), hwnd(w) { InitializeCriticalSection(&lock); }
  HRESULT setup(const DXGI_SWAP_CHAIN_DESC1 &d, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fullscreen,
                IDXGIOutput *o) {
    wchar_t state[4]{};
    auto option = [&](const wchar_t *name, UINT maximum, UINT fallback) {
      if (GetEnvironmentVariableW(name, state, 4) != 1 || state[0] < L'0' ||
          UINT(state[0]) > L'0' + maximum)
        return fallback;
      return UINT(state[0] - L'0');
    };
    req.flags = option(L"HSR_DISPLAY_TIMING", 1, 0);
    req.pool = option(L"HSR_DRAWABLES", 3, 2) == 3 ? 3 : 2;
    pending = option(L"HSR_QUEUE_DEPTH", 3, 1);
    if (fullscreen)
      fs = *fullscreen;
    else
      fs.Windowed = TRUE;
    restrictOutput = o;
    dev->GetImmediateContext(&context);
    if (!context)
      return E_FAIL;
    D3D11_BUFFER_DESC b{};
    b.ByteWidth = 16;
    b.Usage = D3D11_USAGE_DEFAULT;
    b.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    HRESULT hr = dev->CreateBuffer(&b, nullptr, &metadata);
    if (FAILED(hr))
      return hr;
    return allocate(d);
  }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (id != IID_IUnknown && id != __uuidof(IDXGIObject) && id != __uuidof(IDXGIDeviceSubObject) &&
        id != __uuidof(IDXGISwapChain) && id != __uuidof(IDXGISwapChain1))
      return E_NOINTERFACE;
    *out = static_cast<IDXGISwapChain1 *>(this);
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
  ULONG STDMETHODCALLTYPE Release() override {
    auto n = InterlockedDecrement(&refs);
    if (!n)
      delete this;
    return n;
  }
  HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID k, UINT n, const void *p) override {
    return metadata->SetPrivateData(k, n, p);
  }
  HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID k, const IUnknown *p) override {
    return metadata->SetPrivateDataInterface(k, p);
  }
  HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID k, UINT *n, void *p) override {
    return metadata->GetPrivateData(k, n, p);
  }
  HRESULT STDMETHODCALLTYPE GetParent(REFIID id, void **out) override {
    return dev->parent()->QueryInterface(id, out);
  }
  HRESULT STDMETHODCALLTYPE GetDevice(REFIID id, void **out) override {
    return dev->QueryInterface(id, out);
  }
  HRESULT STDMETHODCALLTYPE Present(UINT sync, UINT flags) override {
    if (sync > 4)
      return DXGI_ERROR_INVALID_CALL;
    Guard guard(lock);
    if (IsIconic(hwnd))
      return DXGI_STATUS_OCCLUDED;
    if (flags & DXGI_PRESENT_TEST)
      return S_OK;
    LONGLONG entered = (req.flags & 1) ? ticks() : 0;
    if (FAILED(InterlockedCompareExchange(&fault, 0, 0)))
      return InterlockedCompareExchange(&fault, 0, 0);
    if (!worker) {
      HRESULT begin = start();
      if (FAILED(begin)) {
        InterlockedExchange(&fault, begin);
        return begin;
      }
    }
    HRESULT hr = InterlockedCompareExchange(&fault, 0, 0);
    if (FAILED(hr))
      return hr;
    // Reuse three backing textures, independently of how many frames
    // are allowed between the game and the window.
    UINT limit = 3;
    dev->GetMaximumFrameLatency(&limit);
    if (limit > pending)
      limit = pending;
    if (limit && limit < 3 && issued >= limit) {
      hr = waitSubmitted(UINT((issued - limit) % 3));
      if (FAILED(hr))
        return hr;
    }
    UINT i = UINT(issued % 3);
    hr = retire(i);
    if (FAILED(hr))
      return hr;
    auto &s = slots[i];
    s.sync = sync;
    s.value = issued + 1;
    s.entered = entered;
    context->CopyResource(s.texture.Get(), target.Get());
    hr = queue->Signal(fence.Get(), s.value);
    if (FAILED(hr))
      return hr;
    context->Flush();
    ResetEvent(s.ready);
    s.submitted = true;
    if (!ReleaseSemaphore(work, 1, nullptr)) {
      s.submitted = false;
      return HRESULT_FROM_WIN32(GetLastError());
    }
    ++issued;
    return pending ? S_OK : waitSubmitted(i);
  }
  HRESULT STDMETHODCALLTYPE GetBuffer(UINT i, REFIID id, void **out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (i != 0)
      return DXGI_ERROR_INVALID_CALL;
    if (id != __uuidof(ID3D11Texture2D) && id != __uuidof(ID3D11Texture2D1) &&
        id != __uuidof(ID3D11Resource) && id != __uuidof(ID3D11DeviceChild) && id != IID_IUnknown)
      return E_NOINTERFACE;
    Guard guard(lock);
    return target->QueryInterface(id, out);
  }
  HRESULT STDMETHODCALLTYPE SetFullscreenState(BOOL full, IDXGIOutput *out) override {
    if (!full && out)
      return DXGI_ERROR_INVALID_CALL;
    if (full && fs.Windowed)
      return DXGI_ERROR_NOT_CURRENTLY_AVAILABLE;
    fs.Windowed = !full;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetFullscreenState(BOOL *full, IDXGIOutput **out) override {
    if (full)
      *full = !fs.Windowed;
    if (out) {
      *out = nullptr;
      if (!fs.Windowed)
        return GetContainingOutput(out);
    }
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetDesc(DXGI_SWAP_CHAIN_DESC *d) override {
    if (!d)
      return E_POINTER;
    Guard guard(lock);
    d->BufferDesc = {spec.Width,  spec.Height,         fs.RefreshRate,
                     spec.Format, fs.ScanlineOrdering, fs.Scaling};
    d->SampleDesc = spec.SampleDesc;
    d->BufferUsage = spec.BufferUsage;
    d->BufferCount = spec.BufferCount;
    d->OutputWindow = hwnd;
    d->Windowed = fs.Windowed;
    d->SwapEffect = spec.SwapEffect;
    d->Flags = spec.Flags;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE ResizeBuffers(UINT count, UINT w, UINT h, DXGI_FORMAT format,
                                          UINT flags) override {
    Guard guard(lock);
    auto d = spec;
    if (count)
      d.BufferCount = count;
    d.Width = w;
    d.Height = h;
    d.Flags = flags;
    if (format != DXGI_FORMAT_UNKNOWN)
      d.Format = format;
    return allocate(d);
  }
  HRESULT STDMETHODCALLTYPE ResizeTarget(const DXGI_MODE_DESC *m) override {
    if (!m || !m->Width || !m->Height || m->Width > 16384 || m->Height > 16384)
      return E_INVALIDARG;
    if (!fs.Windowed)
      return DXGI_ERROR_NOT_CURRENTLY_AVAILABLE;
    RECT r{0, 0, LONG(m->Width), LONG(m->Height)};
    if (!AdjustWindowRectEx(&r, GetWindowLongW(hwnd, GWL_STYLE), !!GetMenu(hwnd),
                            GetWindowLongW(hwnd, GWL_EXSTYLE)))
      return E_FAIL;
    return SetWindowPos(hwnd, nullptr, 0, 0, r.right - r.left, r.bottom - r.top,
                        SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOZORDER)
               ? S_OK
               : E_FAIL;
  }
  HRESULT STDMETHODCALLTYPE GetContainingOutput(IDXGIOutput **out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    ComPtr<IDXGIAdapter> a;
    HRESULT hr = dev->GetAdapter(&a);
    if (FAILED(hr))
      return hr;
    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    for (UINT i = 0; i < 32; i++) {
      ComPtr<IDXGIOutput> o;
      if (FAILED(a->EnumOutputs(i, &o)))
        break;
      DXGI_OUTPUT_DESC d{};
      if (SUCCEEDED(o->GetDesc(&d)) && d.Monitor == mon)
        return o.CopyTo(out);
    }
    return a->EnumOutputs(0, out);
  }
  HRESULT STDMETHODCALLTYPE GetFrameStatistics(DXGI_FRAME_STATISTICS *) override {
    return DXGI_ERROR_FRAME_STATISTICS_DISJOINT;
  }
  HRESULT STDMETHODCALLTYPE GetLastPresentCount(UINT *n) override {
    if (!n)
      return E_POINTER;
    Guard g(lock);
    *n = InterlockedCompareExchange(&serial, 0, 0);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetDesc1(DXGI_SWAP_CHAIN_DESC1 *d) override {
    if (!d)
      return E_POINTER;
    Guard g(lock);
    *d = spec;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetFullscreenDesc(DXGI_SWAP_CHAIN_FULLSCREEN_DESC *d) override {
    if (!d)
      return E_POINTER;
    *d = fs;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetHwnd(HWND *w) override {
    if (!w)
      return E_POINTER;
    *w = hwnd;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetCoreWindow(REFIID, void **p) override {
    if (p)
      *p = nullptr;
    return E_NOINTERFACE;
  }
  HRESULT STDMETHODCALLTYPE Present1(UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS *) override {
    return Present(sync, flags);
  }
  BOOL STDMETHODCALLTYPE IsTemporaryMonoSupported() override { return FALSE; }
  HRESULT STDMETHODCALLTYPE GetRestrictToOutput(IDXGIOutput **o) override {
    return o ? restrictOutput.CopyTo(o) : E_POINTER;
  }
  HRESULT STDMETHODCALLTYPE SetBackgroundColor(const DXGI_RGBA *p) override {
    if (!p)
      return E_POINTER;
    background = *p;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetBackgroundColor(DXGI_RGBA *p) override {
    if (!p)
      return E_POINTER;
    *p = background;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE SetRotation(DXGI_MODE_ROTATION r) override {
    return r == DXGI_MODE_ROTATION_IDENTITY ? S_OK : DXGI_ERROR_UNSUPPORTED;
  }
  HRESULT STDMETHODCALLTYPE GetRotation(DXGI_MODE_ROTATION *r) override {
    if (!r)
      return E_POINTER;
    *r = DXGI_MODE_ROTATION_IDENTITY;
    return S_OK;
  }
};
inline HRESULT Device::modern(HWND w, const DXGI_SWAP_CHAIN_DESC1 *d,
                              const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fs, IDXGIOutput *o,
                              IDXGISwapChain1 **out) {
  if (!out)
    return E_POINTER;
  *out = nullptr;
  if (!d || !IsWindow(w))
    return E_INVALIDARG;
  ComPtr<Swap> s;
  s.Attach(new (std::nothrow) Swap(this, w));
  if (!s)
    return E_OUTOFMEMORY;
  HRESULT hr = s->setup(*d, fs, o);
  if (FAILED(hr))
    return hr;
  *out = s.Detach();
  return S_OK;
}
inline HRESULT Device::legacy(DXGI_SWAP_CHAIN_DESC *d, IDXGISwapChain **out) {
  if (!out)
    return E_POINTER;
  *out = nullptr;
  if (!d)
    return E_INVALIDARG;
  const auto &m = d->BufferDesc;
  DXGI_SWAP_CHAIN_DESC1 spec = {m.Width,        m.Height,
                                m.Format,       FALSE,
                                d->SampleDesc,  d->BufferUsage,
                                d->BufferCount, DXGI_SCALING_STRETCH,
                                d->SwapEffect,  DXGI_ALPHA_MODE_IGNORE,
                                d->Flags};
  DXGI_SWAP_CHAIN_FULLSCREEN_DESC fs = {m.RefreshRate, m.ScanlineOrdering, m.Scaling, d->Windowed};
  ComPtr<IDXGISwapChain1> s;
  auto hr = modern(d->OutputWindow, &spec, &fs, nullptr, &s);
  if (SUCCEEDED(hr))
    *out = s.Detach();
  return hr;
}
