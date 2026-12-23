// Standard D3D11 method signatures from the mingw-w64 SDK. The Apple device owns all resources.
HRESULT STDMETHODCALLTYPE CreateBuffer(const D3D11_BUFFER_DESC *pDesc,
                                       const D3D11_SUBRESOURCE_DATA *pInitialData,
                                       ID3D11Buffer **ppBuffer) override {
  return d0->CreateBuffer(pDesc, pInitialData, ppBuffer);
}
HRESULT STDMETHODCALLTYPE CreateTexture1D(const D3D11_TEXTURE1D_DESC *pDesc,
                                          const D3D11_SUBRESOURCE_DATA *pInitialData,
                                          ID3D11Texture1D **ppTexture1D) override {
  return d0->CreateTexture1D(pDesc, pInitialData, ppTexture1D);
}
HRESULT STDMETHODCALLTYPE CreateTexture2D(const D3D11_TEXTURE2D_DESC *pDesc,
                                          const D3D11_SUBRESOURCE_DATA *pInitialData,
                                          ID3D11Texture2D **ppTexture2D) override {
  return d0->CreateTexture2D(pDesc, pInitialData, ppTexture2D);
}
HRESULT STDMETHODCALLTYPE CreateTexture3D(const D3D11_TEXTURE3D_DESC *pDesc,
                                          const D3D11_SUBRESOURCE_DATA *pInitialData,
                                          ID3D11Texture3D **ppTexture3D) override {
  return d0->CreateTexture3D(pDesc, pInitialData, ppTexture3D);
}
HRESULT STDMETHODCALLTYPE CreateShaderResourceView(ID3D11Resource *pResource,
                                                   const D3D11_SHADER_RESOURCE_VIEW_DESC *pDesc,
                                                   ID3D11ShaderResourceView **ppSRView) override {
  return d0->CreateShaderResourceView(pResource, pDesc, ppSRView);
}
HRESULT STDMETHODCALLTYPE CreateUnorderedAccessView(ID3D11Resource *pResource,
                                                    const D3D11_UNORDERED_ACCESS_VIEW_DESC *pDesc,
                                                    ID3D11UnorderedAccessView **ppUAView) override {
  return d0->CreateUnorderedAccessView(pResource, pDesc, ppUAView);
}
HRESULT STDMETHODCALLTYPE CreateRenderTargetView(ID3D11Resource *pResource,
                                                 const D3D11_RENDER_TARGET_VIEW_DESC *pDesc,
                                                 ID3D11RenderTargetView **ppRTView) override {
  return d0->CreateRenderTargetView(pResource, pDesc, ppRTView);
}
HRESULT STDMETHODCALLTYPE CreateDepthStencilView(ID3D11Resource *pResource,
                                                 const D3D11_DEPTH_STENCIL_VIEW_DESC *pDesc,
                                                 ID3D11DepthStencilView **ppDepthStencilView) override {
  return d0->CreateDepthStencilView(pResource, pDesc, ppDepthStencilView);
}
HRESULT STDMETHODCALLTYPE CreateInputLayout(const D3D11_INPUT_ELEMENT_DESC *pInputElementDescs,
                                            UINT NumElements,
                                            const void *pShaderBytecodeWithInputSignature,
                                            SIZE_T BytecodeLength,
                                            ID3D11InputLayout **ppInputLayout) override {
  return d0->CreateInputLayout(pInputElementDescs, NumElements, pShaderBytecodeWithInputSignature,
                               BytecodeLength, ppInputLayout);
}
HRESULT STDMETHODCALLTYPE CreateVertexShader(const void *pShaderBytecode, SIZE_T BytecodeLength,
                                             ID3D11ClassLinkage *pClassLinkage,
                                             ID3D11VertexShader **ppVertexShader) override {
  return d0->CreateVertexShader(pShaderBytecode, BytecodeLength, pClassLinkage, ppVertexShader);
}
HRESULT STDMETHODCALLTYPE CreateGeometryShader(const void *pShaderBytecode, SIZE_T BytecodeLength,
                                               ID3D11ClassLinkage *pClassLinkage,
                                               ID3D11GeometryShader **ppGeometryShader) override {
  return d0->CreateGeometryShader(pShaderBytecode, BytecodeLength, pClassLinkage, ppGeometryShader);
}
HRESULT STDMETHODCALLTYPE CreateGeometryShaderWithStreamOutput(
    const void *pShaderBytecode, SIZE_T BytecodeLength, const D3D11_SO_DECLARATION_ENTRY *pSODeclaration,
    UINT NumEntries, const UINT *pBufferStrides, UINT NumStrides, UINT RasterizedStream,
    ID3D11ClassLinkage *pClassLinkage, ID3D11GeometryShader **ppGeometryShader) override {
  return d0->CreateGeometryShaderWithStreamOutput(pShaderBytecode, BytecodeLength, pSODeclaration,
                                                  NumEntries, pBufferStrides, NumStrides,
                                                  RasterizedStream, pClassLinkage, ppGeometryShader);
}
HRESULT STDMETHODCALLTYPE CreatePixelShader(const void *pShaderBytecode, SIZE_T BytecodeLength,
                                            ID3D11ClassLinkage *pClassLinkage,
                                            ID3D11PixelShader **ppPixelShader) override {
  return d0->CreatePixelShader(pShaderBytecode, BytecodeLength, pClassLinkage, ppPixelShader);
}
HRESULT STDMETHODCALLTYPE CreateHullShader(const void *pShaderBytecode, SIZE_T BytecodeLength,
                                           ID3D11ClassLinkage *pClassLinkage,
                                           ID3D11HullShader **ppHullShader) override {
  return d0->CreateHullShader(pShaderBytecode, BytecodeLength, pClassLinkage, ppHullShader);
}
HRESULT STDMETHODCALLTYPE CreateDomainShader(const void *pShaderBytecode, SIZE_T BytecodeLength,
                                             ID3D11ClassLinkage *pClassLinkage,
                                             ID3D11DomainShader **ppDomainShader) override {
  return d0->CreateDomainShader(pShaderBytecode, BytecodeLength, pClassLinkage, ppDomainShader);
}
HRESULT STDMETHODCALLTYPE CreateComputeShader(const void *pShaderBytecode, SIZE_T BytecodeLength,
                                              ID3D11ClassLinkage *pClassLinkage,
                                              ID3D11ComputeShader **ppComputeShader) override {
  return d0->CreateComputeShader(pShaderBytecode, BytecodeLength, pClassLinkage, ppComputeShader);
}
HRESULT STDMETHODCALLTYPE CreateClassLinkage(ID3D11ClassLinkage **ppLinkage) override {
  return d0->CreateClassLinkage(ppLinkage);
}
HRESULT STDMETHODCALLTYPE CreateBlendState(const D3D11_BLEND_DESC *pBlendStateDesc,
                                           ID3D11BlendState **ppBlendState) override {
  return d0->CreateBlendState(pBlendStateDesc, ppBlendState);
}
HRESULT STDMETHODCALLTYPE
CreateDepthStencilState(const D3D11_DEPTH_STENCIL_DESC *pDepthStencilDesc,
                        ID3D11DepthStencilState **ppDepthStencilState) override {
  return d0->CreateDepthStencilState(pDepthStencilDesc, ppDepthStencilState);
}
HRESULT STDMETHODCALLTYPE CreateRasterizerState(const D3D11_RASTERIZER_DESC *pRasterizerDesc,
                                                ID3D11RasterizerState **ppRasterizerState) override {
  return d0->CreateRasterizerState(pRasterizerDesc, ppRasterizerState);
}
HRESULT STDMETHODCALLTYPE CreateSamplerState(const D3D11_SAMPLER_DESC *pSamplerDesc,
                                             ID3D11SamplerState **ppSamplerState) override {
  return d0->CreateSamplerState(pSamplerDesc, ppSamplerState);
}
HRESULT STDMETHODCALLTYPE CreateQuery(const D3D11_QUERY_DESC *pQueryDesc,
                                      ID3D11Query **ppQuery) override {
  return d0->CreateQuery(pQueryDesc, ppQuery);
}
HRESULT STDMETHODCALLTYPE CreatePredicate(const D3D11_QUERY_DESC *pPredicateDesc,
                                          ID3D11Predicate **ppPredicate) override {
  return d0->CreatePredicate(pPredicateDesc, ppPredicate);
}
HRESULT STDMETHODCALLTYPE CreateCounter(const D3D11_COUNTER_DESC *pCounterDesc,
                                        ID3D11Counter **ppCounter) override {
  return d0->CreateCounter(pCounterDesc, ppCounter);
}
HRESULT STDMETHODCALLTYPE CreateDeferredContext(UINT ContextFlags,
                                                ID3D11DeviceContext **ppDeferredContext) override {
  return d0->CreateDeferredContext(ContextFlags, ppDeferredContext);
}
HRESULT STDMETHODCALLTYPE OpenSharedResource(HANDLE hResource, REFIID ReturnedInterface,
                                             void **ppResource) override {
  return d0->OpenSharedResource(hResource, ReturnedInterface, ppResource);
}
HRESULT STDMETHODCALLTYPE CheckFormatSupport(DXGI_FORMAT Format, UINT *pFormatSupport) override {
  return d0->CheckFormatSupport(Format, pFormatSupport);
}
HRESULT STDMETHODCALLTYPE CheckMultisampleQualityLevels(DXGI_FORMAT Format, UINT SampleCount,
                                                        UINT *pNumQualityLevels) override {
  return d0->CheckMultisampleQualityLevels(Format, SampleCount, pNumQualityLevels);
}
void STDMETHODCALLTYPE CheckCounterInfo(D3D11_COUNTER_INFO *pCounterInfo) override {
  return d0->CheckCounterInfo(pCounterInfo);
}
HRESULT STDMETHODCALLTYPE CheckCounter(const D3D11_COUNTER_DESC *pDesc, D3D11_COUNTER_TYPE *pType,
                                       UINT *pActiveCounters, LPSTR szName, UINT *pNameLength,
                                       LPSTR szUnits, UINT *pUnitsLength, LPSTR szDescription,
                                       UINT *pDescriptionLength) override {
  return d0->CheckCounter(pDesc, pType, pActiveCounters, szName, pNameLength, szUnits, pUnitsLength,
                          szDescription, pDescriptionLength);
}
HRESULT STDMETHODCALLTYPE CheckFeatureSupport(D3D11_FEATURE Feature, void *pFeatureSupportData,
                                              UINT FeatureSupportDataSize) override {
  return d0->CheckFeatureSupport(Feature, pFeatureSupportData, FeatureSupportDataSize);
}
HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID guid, UINT *pDataSize, void *pData) override {
  return d0->GetPrivateData(guid, pDataSize, pData);
}
HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID guid, UINT DataSize, const void *pData) override {
  return d0->SetPrivateData(guid, DataSize, pData);
}
HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID guid, const IUnknown *pData) override {
  return d0->SetPrivateDataInterface(guid, pData);
}
D3D_FEATURE_LEVEL STDMETHODCALLTYPE GetFeatureLevel() override { return d0->GetFeatureLevel(); }
UINT STDMETHODCALLTYPE GetCreationFlags() override { return d0->GetCreationFlags(); }
HRESULT STDMETHODCALLTYPE GetDeviceRemovedReason() override { return d0->GetDeviceRemovedReason(); }
void STDMETHODCALLTYPE GetImmediateContext(ID3D11DeviceContext **ppImmediateContext) override {
  return d0->GetImmediateContext(ppImmediateContext);
}
HRESULT STDMETHODCALLTYPE SetExceptionMode(UINT RaiseFlags) override {
  return d0->SetExceptionMode(RaiseFlags);
}
UINT STDMETHODCALLTYPE GetExceptionMode() override { return d0->GetExceptionMode(); }
void STDMETHODCALLTYPE GetImmediateContext1(ID3D11DeviceContext1 **ppImmediateContext) override {
  return d1->GetImmediateContext1(ppImmediateContext);
}
HRESULT STDMETHODCALLTYPE CreateDeferredContext1(UINT ContextFlags,
                                                 ID3D11DeviceContext1 **ppDeferredContext) override {
  return d1->CreateDeferredContext1(ContextFlags, ppDeferredContext);
}
HRESULT STDMETHODCALLTYPE CreateBlendState1(const D3D11_BLEND_DESC1 *pBlendStateDesc,
                                            ID3D11BlendState1 **ppBlendState) override {
  return d1->CreateBlendState1(pBlendStateDesc, ppBlendState);
}
HRESULT STDMETHODCALLTYPE CreateRasterizerState1(const D3D11_RASTERIZER_DESC1 *pRasterizerDesc,
                                                 ID3D11RasterizerState1 **ppRasterizerState) override {
  return d1->CreateRasterizerState1(pRasterizerDesc, ppRasterizerState);
}
HRESULT STDMETHODCALLTYPE CreateDeviceContextState(UINT Flags, const D3D_FEATURE_LEVEL *pFeatureLevels,
                                                   UINT FeatureLevels, UINT SDKVersion,
                                                   REFIID EmulatedInterface,
                                                   D3D_FEATURE_LEVEL *pChosenFeatureLevel,
                                                   ID3DDeviceContextState **ppContextState) override {
  return d1->CreateDeviceContextState(Flags, pFeatureLevels, FeatureLevels, SDKVersion,
                                      EmulatedInterface, pChosenFeatureLevel, ppContextState);
}
HRESULT STDMETHODCALLTYPE OpenSharedResource1(HANDLE hResource, REFIID returnedInterface,
                                              void **ppResource) override {
  return d1->OpenSharedResource1(hResource, returnedInterface, ppResource);
}
HRESULT STDMETHODCALLTYPE OpenSharedResourceByName(LPCWSTR lpName, DWORD dwDesiredAccess,
                                                   REFIID returnedInterface,
                                                   void **ppResource) override {
  return d1->OpenSharedResourceByName(lpName, dwDesiredAccess, returnedInterface, ppResource);
}
void STDMETHODCALLTYPE GetImmediateContext2(ID3D11DeviceContext2 **context) override {
  return d2->GetImmediateContext2(context);
}
HRESULT STDMETHODCALLTYPE CreateDeferredContext2(UINT flags, ID3D11DeviceContext2 **context) override {
  return d2->CreateDeferredContext2(flags, context);
}
void STDMETHODCALLTYPE GetResourceTiling(ID3D11Resource *resource, UINT *tile_count,
                                         D3D11_PACKED_MIP_DESC *mip_desc, D3D11_TILE_SHAPE *tile_shape,
                                         UINT *subresource_tiling_count, UINT first_subresource_tiling,
                                         D3D11_SUBRESOURCE_TILING *subresource_tiling) override {
  return d2->GetResourceTiling(resource, tile_count, mip_desc, tile_shape, subresource_tiling_count,
                               first_subresource_tiling, subresource_tiling);
}
HRESULT STDMETHODCALLTYPE CheckMultisampleQualityLevels1(DXGI_FORMAT format, UINT sample_count,
                                                         UINT flags,
                                                         UINT *quality_level_count) override {
  return d2->CheckMultisampleQualityLevels1(format, sample_count, flags, quality_level_count);
}
HRESULT STDMETHODCALLTYPE CreateTexture2D1(const D3D11_TEXTURE2D_DESC1 *desc,
                                           const D3D11_SUBRESOURCE_DATA *initial_data,
                                           ID3D11Texture2D1 **texture) override {
  return d3->CreateTexture2D1(desc, initial_data, texture);
}
HRESULT STDMETHODCALLTYPE CreateTexture3D1(const D3D11_TEXTURE3D_DESC1 *desc,
                                           const D3D11_SUBRESOURCE_DATA *initial_data,
                                           ID3D11Texture3D1 **texture) override {
  return d3->CreateTexture3D1(desc, initial_data, texture);
}
HRESULT STDMETHODCALLTYPE CreateRasterizerState2(const D3D11_RASTERIZER_DESC2 *desc,
                                                 ID3D11RasterizerState2 **state) override {
  return d3->CreateRasterizerState2(desc, state);
}
HRESULT STDMETHODCALLTYPE CreateShaderResourceView1(ID3D11Resource *resource,
                                                    const D3D11_SHADER_RESOURCE_VIEW_DESC1 *desc,
                                                    ID3D11ShaderResourceView1 **view) override {
  return d3->CreateShaderResourceView1(resource, desc, view);
}
HRESULT STDMETHODCALLTYPE CreateUnorderedAccessView1(ID3D11Resource *resource,
                                                     const D3D11_UNORDERED_ACCESS_VIEW_DESC1 *desc,
                                                     ID3D11UnorderedAccessView1 **view) override {
  return d3->CreateUnorderedAccessView1(resource, desc, view);
}
HRESULT STDMETHODCALLTYPE CreateRenderTargetView1(ID3D11Resource *resource,
                                                  const D3D11_RENDER_TARGET_VIEW_DESC1 *desc,
                                                  ID3D11RenderTargetView1 **view) override {
  return d3->CreateRenderTargetView1(resource, desc, view);
}
HRESULT STDMETHODCALLTYPE CreateQuery1(const D3D11_QUERY_DESC1 *desc, ID3D11Query1 **query) override {
  return d3->CreateQuery1(desc, query);
}
void STDMETHODCALLTYPE GetImmediateContext3(ID3D11DeviceContext3 **context) override {
  return d3->GetImmediateContext3(context);
}
HRESULT STDMETHODCALLTYPE CreateDeferredContext3(UINT flags, ID3D11DeviceContext3 **context) override {
  return d3->CreateDeferredContext3(flags, context);
}
void STDMETHODCALLTYPE WriteToSubresource(ID3D11Resource *dst_resource, UINT dst_subresource,
                                          const D3D11_BOX *dst_box, const void *src_data,
                                          UINT src_row_pitch, UINT src_depth_pitch) override {
  return d3->WriteToSubresource(dst_resource, dst_subresource, dst_box, src_data, src_row_pitch,
                                src_depth_pitch);
}
void STDMETHODCALLTYPE ReadFromSubresource(void *dst_data, UINT dst_row_pitch, UINT dst_depth_pitch,
                                           ID3D11Resource *src_resource, UINT src_subresource,
                                           const D3D11_BOX *src_box) override {
  return d3->ReadFromSubresource(dst_data, dst_row_pitch, dst_depth_pitch, src_resource, src_subresource,
                                 src_box);
}
HRESULT STDMETHODCALLTYPE RegisterDeviceRemovedEvent(HANDLE event, DWORD *cookie) override {
  return d4->RegisterDeviceRemovedEvent(event, cookie);
}
void STDMETHODCALLTYPE UnregisterDeviceRemoved(DWORD cookie) override {
  return d4->UnregisterDeviceRemoved(cookie);
}
HRESULT STDMETHODCALLTYPE OpenSharedFence(HANDLE handle, REFIID iid, void **fence) override {
  return d5->OpenSharedFence(handle, iid, fence);
}
HRESULT STDMETHODCALLTYPE CreateFence(UINT64 initial_value, D3D11_FENCE_FLAG flags, REFIID iid,
                                      void **fence) override {
  return d5->CreateFence(initial_value, flags, iid, fence);
}
