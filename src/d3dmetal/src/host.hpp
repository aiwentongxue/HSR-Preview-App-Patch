#pragma once
#include "metal.hpp"
#include <winternl.h>
struct Host {
  using Call = NTSTATUS(WINAPI *)(ULONG64, UINT, void *);
  using Query = NTSTATUS(WINAPI *)(HANDLE, PVOID, ULONG, PVOID, SIZE_T, PSIZE_T);
  Call call = nullptr;
  ULONG64 module[2]{};
  HRESULT load() {
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    call = fn<Call>(ntdll, "__wine_unix_call");
    Query query = fn<Query>(ntdll, "NtQueryVirtualMemory");
    if (!query || !call)
      return E_NOINTERFACE;
    wchar_t fullname[2048]{};
    if (!cxFile(fullname, LR"(\lib\hsr\graphics\MetalFactory.so)", true))
      return E_FAIL;
    UNICODE_STRING name{};
    name.Buffer = fullname;
    name.Length = USHORT(std::wcslen(fullname) * sizeof(wchar_t));
    name.MaximumLength = sizeof(fullname);
    constexpr unsigned MemoryWineLoadUnixLibByName = 1002;
    SIZE_T length = 0;
    NTSTATUS st =
        query(GetCurrentProcess(), &name, MemoryWineLoadUnixLibByName, module, sizeof(module), &length);
    if (st != 0 || !module[0] || !module[1]) {
      return E_FAIL;
    }
    return S_OK;
  }
};
