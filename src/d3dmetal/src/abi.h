#pragma once
#include <stdint.h>
typedef int32_t Status;
enum { BUILD_DEVICE, OPEN_DISPLAY, SUBMIT_FRAME, CLOSE_DISPLAY, DRAIN, RETIRE_SLOT, IMPORT_IMAGE };
enum { INTEROP_VERSION = 7 };
typedef struct {
  uint32_t a;
  uint16_t b, c;
  uint8_t d[8];
} Id;
typedef struct {
  uint32_t version, flags;
  Id factory_iid;
  const void *levels;
  uint32_t count, sdk;
  void *device;
  uint32_t level;
  int32_t hr;
  uint32_t vendor, device_id;
} DeviceRequest;
typedef struct {
  uint32_t version, format;
  void *token, *window;
  void *resource;
  uint32_t width, height, slot, sync;
  int32_t hr;
  uint32_t serial;
  uint64_t drawable_ns, elapsed_ns;
  uint32_t pool, flags;
} DisplayRequest;
#if defined(__cplusplus)
static_assert(sizeof(DeviceRequest) == 64 && sizeof(DisplayRequest) == 80);
#else
_Static_assert(sizeof(DeviceRequest) == 64 && sizeof(DisplayRequest) == 80, "ABI");
#endif
