// Adapted from 3Shain/dxmt v0.80. Copyright (c) 2023 Feifan He. MIT, see licenses/DXMT-MIT.txt.
#pragma once
#include "d3d11.h"

struct MTL_TEMPORAL_UPSCALE_D3D11_DESC {
  UINT InputContentWidth;  // can be 0, which means full width
  UINT InputContentHeight; // can be 0, which means full height
  BOOL AutoExposure;
  BOOL InReset;
  BOOL DepthReversed;
  BOOL MotionVectorInDisplayRes;
  ID3D11Resource *Color;
  ID3D11Resource *Depth;
  ID3D11Resource *MotionVector;
  ID3D11Resource *Output;
  FLOAT MotionVectorScaleX;
  FLOAT MotionVectorScaleY;
  FLOAT PreExposure;
  ID3D11Resource *ExposureTexture;
  FLOAT JitterOffsetX;
  FLOAT JitterOffsetY;
};

struct IMTLD3D11ContextExt : public IUnknown {
  virtual void STDMETHODCALLTYPE TemporalUpscale(const MTL_TEMPORAL_UPSCALE_D3D11_DESC *pDesc) = 0;
  virtual void STDMETHODCALLTYPE BeginUAVOverlap() = 0;
  virtual void STDMETHODCALLTYPE EndUAVOverlap() = 0;
};

typedef enum MTL_FEATURE {
  MTL_FEATURE_METALFX_TEMPORAL_SCALER = 0,
} MTL_FEATURE;

struct IMTLD3D11ContextExt1 : public IMTLD3D11ContextExt {
  virtual HRESULT STDMETHODCALLTYPE CheckFeatureSupport(MTL_FEATURE Feature, void *pFeatureSupportData,
                                                        UINT FeatureSupportDataSize) = 0;
};

__CRT_UUID_DECL(IMTLD3D11ContextExt1, 0x19a8e35a, 0x38be, 0x418f, 0x94, 0xe3, 0x9f, 0x73, 0x23, 0x93,
                0x68, 0x70)
__CRT_UUID_DECL(IMTLD3D11ContextExt, 0x43ace3ce, 0x1956, 0x448b, 0xa4, 0xeb, 0xae, 0xe6, 0x8b, 0xde,
                0xb2, 0x83)
