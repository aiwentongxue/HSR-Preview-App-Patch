#pragma once
#include "metal.hpp"
// Keep the display factory, output associations and LUID of the native adapter.
// Mirror the compatibility vendor and device IDs reported by the active renderer.
class RenderAdapter final : public IDXGIAdapter2 {
  LONG refs = 1;
  ComPtr<IDXGIAdapter1> base;
  ComPtr<IDXGIAdapter2> v2;
  UINT vendor, device;
  template <class T> HRESULT describe(T *p, HRESULT result) {
    if (SUCCEEDED(result) && p) {
      p->VendorId = vendor;
      p->DeviceId = device;
    }
    return result;
  }

public:
  RenderAdapter(IDXGIAdapter1 *actual, UINT v, UINT d) : base(actual), vendor(v), device(d) {
    base.As(&v2);
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
  ULONG STDMETHODCALLTYPE Release() override {
    ULONG r = InterlockedDecrement(&refs);
    if (!r)
      delete this;
    return r;
  }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **o) override {
    if (!o)
      return E_POINTER;
    *o = nullptr;
    if (id == IID_IUnknown || id == __uuidof(IDXGIObject) || id == __uuidof(IDXGIAdapter) ||
        id == __uuidof(IDXGIAdapter1) || (v2 && id == __uuidof(IDXGIAdapter2))) {
      *o = static_cast<IDXGIAdapter2 *>(this);
      AddRef();
      return S_OK;
    }
    return E_NOINTERFACE;
  }
  HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID id, UINT n, const void *p) override {
    return base->SetPrivateData(id, n, p);
  }
  HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID id, const IUnknown *p) override {
    return base->SetPrivateDataInterface(id, p);
  }
  HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID id, UINT *n, void *p) override {
    return base->GetPrivateData(id, n, p);
  }
  HRESULT STDMETHODCALLTYPE GetParent(REFIID id, void **o) override { return base->GetParent(id, o); }
  HRESULT STDMETHODCALLTYPE EnumOutputs(UINT i, IDXGIOutput **o) override {
    return base->EnumOutputs(i, o);
  }
  HRESULT STDMETHODCALLTYPE CheckInterfaceSupport(REFGUID id, LARGE_INTEGER *v) override {
    return base->CheckInterfaceSupport(id, v);
  }
  HRESULT STDMETHODCALLTYPE GetDesc(DXGI_ADAPTER_DESC *p) override {
    return describe(p, base->GetDesc(p));
  }
  HRESULT STDMETHODCALLTYPE GetDesc1(DXGI_ADAPTER_DESC1 *p) override {
    return describe(p, base->GetDesc1(p));
  }
  HRESULT STDMETHODCALLTYPE GetDesc2(DXGI_ADAPTER_DESC2 *p) override {
    return v2 ? describe(p, v2->GetDesc2(p)) : E_NOINTERFACE;
  }
};
