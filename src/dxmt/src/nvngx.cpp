// DXMT v0.80 NGX implementation. MIT, Feifan He. See licenses/DXMT-MIT.txt.
// Use the active D3D11 context to query the temporal scaler directly.
#include "metal.hpp"
#include "d3d11_interfaces.hpp"
#include "nvngx.hpp"
#include "nvngx_feature.hpp"
#include "nvngx_parameter.hpp"
#include <cmath>
#include <memory>
namespace dxmt {
// GetParameters hands the client a library-owned pointer. Creation and
// release can happen on different threads in the Unity plugin.
static std::unique_ptr<ParametersImpl> legacy;
static SRWLOCK legacyLock = SRWLOCK_INIT;
struct LegacyGuard {
  LegacyGuard() { AcquireSRWLockExclusive(&legacyLock); }
  ~LegacyGuard() { ReleaseSRWLockExclusive(&legacyLock); }
};
NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_Init_Ext(unsigned long long id, const wchar_t *path,
                                                ID3D11Device *device, unsigned int sdk_version,
                                                const void *feature_info) {
  return NVNGX_RESULT_OK;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_Init(unsigned long long id, const wchar_t *path,
                                            ID3D11Device *device, const void *feature_info,
                                            unsigned int sdk_version) {
  return NVNGX_RESULT_OK;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_Init_ProjectID(const char *project, unsigned int engine_type,
                                                      const char *engine_version, const wchar_t *path,
                                                      ID3D11Device *device, unsigned int sdk_version,
                                                      const void *feature_info) {
  return NVNGX_RESULT_OK;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_Init_with_ProjectID(
    const char *project, unsigned int engine_type, const char *engine_version, const wchar_t *path,
    ID3D11Device *device, const void *feature_info, unsigned int sdk_version) {
  return NVNGX_RESULT_OK;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_CreateFeature(ID3D11DeviceContext *context, unsigned int feature,
                                                     NVNGXParameter *params,
                                                     unsigned int **out_handle) {
  if (!context || !params || !out_handle)
    return NVNGX_RESULT_INVALID_PARAMETER;
  *out_handle = nullptr;
  auto parameters = static_cast<ParametersImpl *>(params);
  ComPtr<IMTLD3D11ContextExt1> pCtxExt = nullptr;
  if (FAILED(context->QueryInterface(IID_PPV_ARGS(&pCtxExt))))
    return NVNGX_RESULT_INVALID_PARAMETER;
  if (feature == NVNGX_FEATURE_SUPERSAMPLING) {
    BOOL feature_supported = false;
    if (FAILED(pCtxExt->CheckFeatureSupport(MTL_FEATURE_METALFX_TEMPORAL_SCALER, &feature_supported,
                                            sizeof(feature_supported))))
      return NVNGX_RESULT_FEATURE_NOT_SUPPORTED;
    if (!feature_supported)
      return NVNGX_RESULT_FEATURE_NOT_SUPPORTED;

    std::unique_ptr<DLSSFeature> dlss(new (std::nothrow) DLSSFeature{});
    if (!dlss)
      return NVNGX_RESULT_FAIL;
    dlss->feature = NVNGX_FEATURE_SUPERSAMPLING;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_Width, &dlss->width)))
      return NVNGX_RESULT_INVALID_PARAMETER;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_Height, &dlss->height)))
      return NVNGX_RESULT_INVALID_PARAMETER;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_OutWidth, &dlss->target_width)))
      return NVNGX_RESULT_INVALID_PARAMETER;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_OutHeight, &dlss->target_height)))
      return NVNGX_RESULT_INVALID_PARAMETER;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_PerfQualityValue, &dlss->quality)))
      dlss->quality = 0;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_DLSS_Feature_Create_Flags, &dlss->flag)))
      dlss->flag = 0;
    if (NVNGX_FAILED(parameters->Get("DLSS.Enable.Output.Subrects", &dlss->enable_output_subrects)))
      dlss->enable_output_subrects = 0;

    if (!dlss->width || !dlss->height || !dlss->target_width || !dlss->target_height)
      return NVNGX_RESULT_INVALID_PARAMETER;
    *out_handle = &dlss.release()->handle;
    return NVNGX_RESULT_OK;
  }

  return NVNGX_RESULT_FAIL;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_EvaluateFeature(ID3D11DeviceContext *context,
                                                       const unsigned int *handle,
                                                       NVNGXParameter *params, void *callback) {
  if (!context || !params || !handle)
    return NVNGX_RESULT_INVALID_PARAMETER;
  auto parameters = static_cast<ParametersImpl *>(params);
  switch (static_cast<CommonFeature *>((void *)handle)->feature) {
  case NVNGX_FEATURE_SUPERSAMPLING: {
    auto dlss = static_cast<DLSSFeature *>((void *)handle);

    ComPtr<IMTLD3D11ContextExt> pCtxExt;
    if (FAILED(context->QueryInterface(IID_PPV_ARGS(&pCtxExt))))
      return NVNGX_RESULT_INVALID_PARAMETER;

    ID3D11Resource *input = nullptr, *output = nullptr, *depth = nullptr, *mv = nullptr,
                   *exposure = nullptr;

    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_Color, &input)))
      return NVNGX_RESULT_INVALID_PARAMETER;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_Output, &output)))
      return NVNGX_RESULT_INVALID_PARAMETER;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_Depth, &depth)))
      return NVNGX_RESULT_INVALID_PARAMETER;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_MotionVectors, &mv)))
      return NVNGX_RESULT_INVALID_PARAMETER;
    if (!input || !output || !depth || !mv)
      return NVNGX_RESULT_INVALID_PARAMETER;
    parameters->Get(NVNGX_Parameter_ExposureTexture, &exposure);

    uint32_t width = 0, height = 0;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_DLSS_Render_Subrect_Dimensions_Width, &width)))
      return NVNGX_RESULT_INVALID_PARAMETER;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_DLSS_Render_Subrect_Dimensions_Height, &height)))
      return NVNGX_RESULT_INVALID_PARAMETER;

    MTL_TEMPORAL_UPSCALE_D3D11_DESC desc = {};
    desc.InputContentWidth = width;
    desc.InputContentHeight = height;

    desc.Color = input;
    desc.Output = output;
    desc.Depth = depth;
    desc.MotionVector = mv;
    desc.ExposureTexture = exposure;
    desc.DepthReversed = bool(dlss->flag & NVNGX_DLSS_FLAG_DEPTH_INVERTED);
    desc.AutoExposure = bool(dlss->flag & NVNGX_DLSS_FLAG_AUTO_EXPOSURE);
    desc.MotionVectorInDisplayRes = !bool(dlss->flag & NVNGX_DLSS_FLAG_MV_LOWRES);

    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_Jitter_Offset_X, &desc.JitterOffsetX)))
      desc.JitterOffsetX = 0;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_Jitter_Offset_Y, &desc.JitterOffsetY)))
      desc.JitterOffsetY = 0;

    int reset = 0;
    parameters->Get(NVNGX_Parameter_Reset, &reset);
    desc.InReset = reset;

    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_MV_Scale_X, &desc.MotionVectorScaleX)))
      desc.MotionVectorScaleX = 1.0;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_MV_Scale_Y, &desc.MotionVectorScaleY)))
      desc.MotionVectorScaleY = 1.0;
    if (NVNGX_FAILED(parameters->Get(NVNGX_Parameter_DLSS_Pre_Exposure, &desc.PreExposure)))
      desc.PreExposure = 0;

    pCtxExt->TemporalUpscale(&desc);

    return NVNGX_RESULT_OK;
  }
  default:
    break;
  }
  return NVNGX_RESULT_FAIL;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_Shutdown() {
  LegacyGuard guard;
  legacy.reset();
  return NVNGX_RESULT_OK;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_Shutdown1(ID3D11Device *device) {
  return NVSDK_NGX_D3D11_Shutdown();
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_GetScratchBufferSize(unsigned int feature,
                                                            const NVNGXParameter *params,
                                                            size_t *out_size) {
  if (!out_size)
    return NVNGX_RESULT_INVALID_PARAMETER;
  *out_size = 0;
  return NVNGX_RESULT_OK;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_ReleaseFeature(unsigned int *handle) {
  if (!handle)
    return NVNGX_RESULT_INVALID_PARAMETER;
  switch (static_cast<CommonFeature *>((void *)handle)->feature) {
  case NVNGX_FEATURE_SUPERSAMPLING:
    delete static_cast<DLSSFeature *>((void *)handle);
    break;
  default:
    break;
  }
  return NVNGX_RESULT_OK;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_DestroyParameters(NVNGXParameter *params) {
  LegacyGuard guard;
  if (params == legacy.get())
    legacy.reset();
  else
    delete static_cast<ParametersImpl *>(params);
  return NVNGX_RESULT_OK;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_AllocateParameters(NVNGXParameter **out_params) {
  if (!out_params)
    return NVNGX_RESULT_INVALID_PARAMETER;
  *out_params = new (std::nothrow) ParametersImpl();
  if (!*out_params)
    return NVNGX_RESULT_FAIL;
  return NVNGX_RESULT_OK;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_UpdateFeature(const void *app_id, const unsigned int feature) {
  // No downloadable components. The scaler is supplied by the local DXMT runtime.
  return NVNGX_RESULT_OK;
}

inline static NVNGX_RESULT NVNGX_DLSS_GetOptimalSettingsCallback(NVNGXParameter *params) {
  unsigned int width;
  unsigned int height;
  unsigned int out_width;
  unsigned int out_height;
  float scale = 0.0f;
  int perf_quality_value;
  if (!params)
    return NVNGX_RESULT_INVALID_PARAMETER;

  if (params->Get(NVNGX_Parameter_Width, &width) != NVNGX_RESULT_OK ||
      params->Get(NVNGX_Parameter_Height, &height) != NVNGX_RESULT_OK ||
      params->Get(NVNGX_Parameter_PerfQualityValue, &perf_quality_value) != NVNGX_RESULT_OK)
    return NVNGX_RESULT_FAIL;

  switch (perf_quality_value) {
  case NVNGX_PERFQUALITY_ULTRA_PERFORMANCE:
    scale = 1.0f / 3.0f;
    break;
  case NVNGX_PERFQUALITY_MAXPERF:
    scale = 0.5f;
    break;
  case NVNGX_PERFQUALITY_MAXQUALITY:
    scale = 1.0f / 1.5f;
    break;
  case NVNGX_PERFQUALITY_ULTRA_QUALITY:
    scale = 1.0f / 1.3f;
    break;
  case NVNGX_PERFQUALITY_DLAA:
    scale = 1.0f;
    break;
  default:
    scale = 58.0f / 100.0f;
    break;
  }

  out_width = std::ceil(width * scale);
  out_height = std::ceil(height * scale);

  params->Set(NVNGX_Parameter_Scale, scale);
  params->Set(NVNGX_Parameter_SuperSampling_ScaleFactor, scale);
  params->Set(NVNGX_Parameter_OutWidth, out_width);
  params->Set(NVNGX_Parameter_OutHeight, out_height);
  params->Set(NVNGX_Parameter_Sharpness, 0.0f);

  params->Set(NVNGX_Parameter_DLSS_Get_Dynamic_Min_Render_Width, (unsigned int)std::ceil(width / 3.0));
  params->Set(NVNGX_Parameter_DLSS_Get_Dynamic_Min_Render_Height,
              (unsigned int)std::ceil(height / 3.0));

  params->Set(NVNGX_Parameter_DLSS_Get_Dynamic_Max_Render_Width, width);
  params->Set(NVNGX_Parameter_DLSS_Get_Dynamic_Max_Render_Height, height);

  params->Set("DLSSMode", 1);

  params->Set(NVNGX_Parameter_DLSS_Hint_Render_Preset_DLAA, (unsigned int)0);
  params->Set(NVNGX_Parameter_DLSS_Hint_Render_Preset_UltraQuality, (unsigned int)0);
  params->Set(NVNGX_Parameter_DLSS_Hint_Render_Preset_Quality, (unsigned int)0);
  params->Set(NVNGX_Parameter_DLSS_Hint_Render_Preset_Balanced, (unsigned int)0);
  params->Set(NVNGX_Parameter_DLSS_Hint_Render_Preset_Performance, (unsigned int)0);
  params->Set(NVNGX_Parameter_DLSS_Hint_Render_Preset_UltraPerformance, (unsigned int)0);

  return NVNGX_RESULT_OK;
}

inline static NVNGX_RESULT NVNGX_DLSS_GetStatsCallback(NVNGXParameter *params) {
  if (!params)
    return NVNGX_RESULT_INVALID_PARAMETER;
  params->Set("SizeInBytes", 0ull);
  return NVNGX_RESULT_OK;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_GetCapabilityParameters(NVNGXParameter **out_params) try {
  if (!out_params)
    return NVNGX_RESULT_INVALID_PARAMETER;
  *out_params = nullptr;
  auto out_parameters = std::make_unique<ParametersImpl>();

  out_parameters->Set("SuperSampling.Available", 1u);
  out_parameters->Set(NVSDK_NGX_EParameter_SuperSampling_Available, 1u);
  out_parameters->Set("SuperSampling.MinDriverVersionMajor", 0);
  out_parameters->Set("SuperSampling.MinDriverVersionMinor", 0);

  out_parameters->Set("SuperSampling.NeedsUpdatedDriver", 0);
  out_parameters->Set("SuperSampling.FeatureInitResult", 1u);
  out_parameters->Set("Snippet.OptLevel", 0);
  out_parameters->Set("Snippet.IsDevBranch", 0);
  out_parameters->Set(NVNGX_Parameter_DLSSOptimalSettingsCallback,
                      (void *)&NVNGX_DLSS_GetOptimalSettingsCallback);
  out_parameters->Set("DLSSGetStatsCallback", (void *)&NVNGX_DLSS_GetStatsCallback);
  out_parameters->Set(NVNGX_Parameter_Sharpness, 0.0f);
  out_parameters->Set(NVNGX_Parameter_MV_Scale_X, 1.0f);
  out_parameters->Set(NVNGX_Parameter_MV_Scale_Y, 1.0f);
  out_parameters->Set("MV.Offset.X", 0.0f);
  out_parameters->Set("MV.Offset.Y", 0.0f);
  out_parameters->Set("DLSS.Exposure.Scale", 1.0f);
  out_parameters->Set(NVNGX_Parameter_PerfQualityValue, 2);

  out_parameters->Set("CreationNodeMask", 1);
  out_parameters->Set("VisibilityNodeMask", 1);
  out_parameters->Set("DLSS.Enable.Output.Subrects", 1);
  out_parameters->Set("RTXValue", 0);

  *out_params = out_parameters.release();

  return NVNGX_RESULT_OK;
} catch (const std::bad_alloc &) {
  return NVNGX_RESULT_FAIL;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_GetParameters(NVNGXParameter **out_params) {
  // Legacy NGX parameters are owned by the library through Shutdown.
  if (!out_params)
    return NVNGX_RESULT_INVALID_PARAMETER;
  LegacyGuard guard;
  if (!legacy) {
    NVNGXParameter *value = nullptr;
    auto rc = NVSDK_NGX_D3D11_GetCapabilityParameters(&value);
    if (rc != NVNGX_RESULT_OK)
      return rc;
    legacy.reset(static_cast<ParametersImpl *>(value));
  }
  *out_params = legacy.get();
  return NVNGX_RESULT_OK;
}

NVNGX_API NVNGX_RESULT NVSDK_NGX_D3D11_GetFeatureRequirements(
    IDXGIAdapter *adapter, const NVNGX_FeatureDiscoveryInfo *discovery_info,
    NVNGX_FeatureRequirement *requirement) {
  if (!requirement || !discovery_info)
    return NVNGX_RESULT_INVALID_PARAMETER;
  if (discovery_info->FeatureID == NVNGX_FEATURE_SUPERSAMPLING) {
    requirement->FeatureSupported = NVNGX_FEATURE_SUPPORT_RESULT_SUPPORTED;
    requirement->MinHWArchitecture = 0;
    strcpy_s(requirement->MinOSVersion, "10.0.16299.0"); // v1709
    return NVNGX_RESULT_OK;
  }

  requirement->FeatureSupported = NVNGX_FEATURE_SUPPORT_RESULT_UNSUPPORTED;
  return NVNGX_RESULT_FAIL;
}

} // namespace dxmt
