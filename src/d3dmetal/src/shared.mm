#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <memory>
#include <dlfcn.h>
#include "abi.h"
// The ABI here is pinned to the D3DMetal shipped with Preview 27.0.0.41531 (4.0b4).
// Restrict sharing to disposable render targets allocated by this presenter.
struct D3DMSharedBlock;
struct SharedImage {
  id<MTLTexture> texture;
  MTLSharedTextureHandle *handle;
  uint32_t key;
  std::shared_ptr<D3DMSharedBlock> owner;
};
static_assert(sizeof(SharedImage) == 40 && offsetof(SharedImage, owner) == 24);
using OpenImage = SharedImage (*)(id<MTLDevice>, uint32_t);
using GetHandle = Status (*)(void *, void **);
using Release = uint32_t (*)(void *);
extern "C" id<MTLTexture> openFrame(void *provider, id<MTLDevice> gpu, void *resource, NSUInteger width,
                                    NSUInteger height) {
  if (!resource)
    return nil;
  void **methods = *static_cast<void ***>(resource);
  void *key = nullptr;
  Status hr = reinterpret_cast<GetHandle>(methods[8])(resource, &key);
  reinterpret_cast<Release>(methods[2])(resource);
  if (hr != 0 || !key || !provider || !gpu)
    return nil;
  uint32_t localKey = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(key));
  // A D3D11 shared handle carries the handle class in its two high bits.
  if ((localKey & 0xc0000000u) != 0xc0000000u)
    return nil;
  localKey &= 0x3fffffffu;
  auto load = reinterpret_cast<OpenImage>(
      dlsym(provider, "_Z21D3DMOpenSharedTexturePU19objcproto9MTLDevice11objc_objectj"));
  if (!load)
    return nil;
  auto image = load(gpu, localKey);
  if (!image.texture || !image.owner || !image.handle || image.key != localKey ||
      image.texture.device.registryID != gpu.registryID || image.texture.width != width ||
      image.texture.height != height)
    return nil;
  return image.texture;
}
