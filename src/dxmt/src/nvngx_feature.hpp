// Adapted from 3Shain/dxmt v0.80. Copyright (c) 2023 Feifan He. MIT, see licenses/DXMT-MIT.txt.
#pragma once
#include "nvngx.hpp"
#include <cstdint>

namespace dxmt {

struct CommonFeature {
  unsigned int handle;
  NVNGX_FEATURE feature;
};

struct DLSSFeature : CommonFeature {
  uint32_t width;
  uint32_t height;
  uint32_t target_width;
  uint32_t target_height;
  int quality;
  int flag;
  int enable_output_subrects;
};

} // namespace dxmt
