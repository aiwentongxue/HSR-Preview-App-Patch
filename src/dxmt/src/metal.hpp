#pragma once
#define _WIN32_WINNT 0x0a00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <new>
using Microsoft::WRL::ComPtr;
using Ref = uint64_t;
template <typename T> T fn(HMODULE m, const char *s) {
  T r{};
  FARPROC p = m ? GetProcAddress(m, s) : nullptr;
  static_assert(sizeof(p) == sizeof(r));
  std::memcpy(&r, &p, sizeof(p));
  return r;
}
struct Metal {
  HMODULE m;
  Ref(WINAPI *devices)();
  Ref(WINAPI *at)(Ref, Ref);
  Ref(WINAPI *count)(Ref);
  Ref(WINAPI *regid)(Ref);
  Ref(WINAPI *name)(Ref);
  UINT(WINAPI *utf8)(Ref, char *, Ref, Ref);
  void(WINAPI *retain)(Ref);
  void(WINAPI *release)(Ref);
  Ref(WINAPI *pool)();
  bool bind() {
    m = GetModuleHandleW(L"winemetal.dll");
    devices = fn<decltype(devices)>(m, "WMTCopyAllDevices");
    at = fn<decltype(at)>(m, "NSArray_object");
    count = fn<decltype(count)>(m, "NSArray_count");
    regid = fn<decltype(regid)>(m, "MTLDevice_registryID");
    name = fn<decltype(name)>(m, "MTLDevice_name");
    utf8 = fn<decltype(utf8)>(m, "NSString_getCString");
    retain = fn<decltype(retain)>(m, "NSObject_retain");
    release = fn<decltype(release)>(m, "NSObject_release");
    pool = fn<decltype(pool)>(m, "NSAutoreleasePool_alloc_init");
    return devices && at && count && regid && name && utf8 && retain && release && pool;
  }
};
inline Ref id64(LUID luid) {
  return (static_cast<Ref>(static_cast<DWORD>(luid.HighPart)) << 32) | luid.LowPart;
}
#include <cstdarg>
inline void report(const char *format, ...) {
  char s[500];
  va_list ap;
  va_start(ap, format);
  int n = std::vsnprintf(s, sizeof(s), format, ap);
  va_end(ap);
  if (n <= 0 || size_t(n) >= sizeof(s))
    return;
  std::fputs(s, stderr);
  wchar_t value[4] = {};
  if (GetEnvironmentVariableW(L"DXMT_ADAPTER_TRACE", value, 4) != 1 || value[0] != L'1')
    return;
  HANDLE h = CreateFileW(L"C:\\DXMT-Adapter.log", FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                         nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h != INVALID_HANDLE_VALUE) {
    DWORD wrote = 0;
    WriteFile(h, s, n, &wrote, nullptr);
    CloseHandle(h);
  }
}

// Resolve only the libraries in the same Preview installation as the launcher.
#include <cwchar>
inline bool cxFile(wchar_t (&buf)[2048], const wchar_t *tail, bool nt = false) {
  const unsigned n = nt ? 4u : 0u;
  if (nt) std::wmemcpy(buf, LR"(\??\)", 4);
  const DWORD count = GetEnvironmentVariableW(L"HSR_CX_ROOT", buf+n, 2048-n);
  if (count < 4 || n+count >= 2048 || std::wcsncmp(buf+n, L"Z:\\", 3) ||
      std::wcslen(tail) >= 2048-n-count)
    return false;
  std::wcscpy(buf+n+count, tail);
  return true;
}
