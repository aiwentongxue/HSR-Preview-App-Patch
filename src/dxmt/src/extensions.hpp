#pragma once
#include "metal.hpp"
#include "d3d11_interfaces.hpp"
namespace interop {
struct ExtensionIDs {
  UINT vendor = 0, device = 0;
  explicit operator bool() const { return vendor != 0; }
};
inline ExtensionIDs extensionIDs(ID3D11Device *device) {
  wchar_t value[4]{};
  if (GetEnvironmentVariableW(L"DXMT_ENABLE_NVEXT", value, 4) != 1 || value[0] != L'1')
    return {};
  ComPtr<ID3D11DeviceContext> ctx;
  device->GetImmediateContext(&ctx);
  ComPtr<IMTLD3D11ContextExt1> ext;
  BOOL ok = FALSE;
  if (!ctx || FAILED(ctx.As(&ext)) || !ext ||
      FAILED(ext->CheckFeatureSupport(MTL_FEATURE_METALFX_TEMPORAL_SCALER, &ok, sizeof(ok))) || !ok)
    return {};
  report("[MetalAdapter] DXMT MetalFX temporal scaler available\n");
  // DXMT 0.80's DXGI compatibility IDs when the NV extension is active.
  return {0x10de, 0};
}
} // namespace interop
