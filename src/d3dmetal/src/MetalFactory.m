// Run D3D11 on CrossOver Preview's existing Apple D3DMetal provider. The
// Microsoft display factory owns the HWND, so display its render target via
// the normal Wine macdrv Metal view on this window.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <dlfcn.h>
#include "abi.h"
#include <time.h>
#import <QuartzCore/CABase.h>
extern id<MTLTexture> openFrame(void *, id<MTLDevice>, void *, NSUInteger, NSUInteger);
static void *loadedProvider(void) {
  // Use the framework already loaded by Preview. Do not search for or load a second GPU backend.
  Dl_info image = {0};
  if (!dladdr((void *)loadedProvider, &image) || !image.dli_fname)
    return NULL;
  NSString *folder = [[NSString stringWithUTF8String:image.dli_fname] stringByResolvingSymlinksInPath];
  for (int i=0; i<3; i++) folder = [folder stringByDeletingLastPathComponent];
  NSString *framework = [folder stringByAppendingPathComponent:
      @"apple_gptk/external/D3DMetal.framework/Versions/A/D3DMetal"];
  return dlopen(framework.fileSystemRepresentation, RTLD_NOLOAD | RTLD_LOCAL | RTLD_LAZY);
}
typedef Status (*Factory)(uint32_t, const Id *, void **);
typedef Status (*Enumerate)(void *, uint32_t, void **);
typedef uint32_t (*Release)(void *);
typedef Status (*CreateDevice)(void *, uint32_t, void *, uint32_t, const uint32_t *, uint32_t, uint32_t,
                               void **, uint32_t *, void **);
static void *method(void *o, int n) { return (*(void ***)o)[n]; }
static void releaseObject(void *obj) {
  if (obj)
    ((Release)method(obj, 2))(obj);
}
// DXGI_ADAPTER_DESC is a Windows ABI record, even on the macOS side of the
// bridge. GetDesc on this object must use D3DMetal's native calling convention.
typedef struct {
  uint16_t description[128];
  uint32_t vendor, device, subsystem, revision;
  uint64_t dedicatedVideo, dedicatedSystem, sharedSystem, luid;
} RendererDescription;
_Static_assert(sizeof(RendererDescription) == 304, "DXGI_ADAPTER_DESC");
typedef Status (*GetDescription)(void *, RendererDescription *);
static Status buildDevice(void *arg) {
  DeviceRequest *r = arg;
  if (!r || r->version != INTEROP_VERSION)
    return -1;
  void *d = loadedProvider();
  if (!d)
    return -2;
  Factory factory = (Factory)dlsym(d, "CreateDXGIFactory2");
  CreateDevice create = (CreateDevice)dlsym(d, "D3D11CreateDevice");
  if (!factory || !create) {
    dlclose(d);
    return -3;
  }
  @autoreleasepool {
    void *root = NULL, *card = NULL, *second = NULL;
    r->hr = factory(0, &r->factory_iid, &root);
    if (!r->hr && root) {
      Enumerate enumerate = (Enumerate)method(root, 12);
      r->hr = enumerate(root, 0, &card);
      if (!r->hr && card) {
        if ((uint32_t)enumerate(root, 1, &second) != 0x887a0002 || second)
          r->hr = (Status)0x887a0004;
        else {
          RendererDescription desc = {0};
          GetDescription describe = (GetDescription)method(card, 8);
          if (describe && !describe(card, &desc)) {
            r->vendor = desc.vendor;
            r->device_id = desc.device;
          }
          r->hr =
              create(card, 0, NULL, r->flags, r->levels, r->count, r->sdk, &r->device, &r->level, NULL);
        }
      }
    }
    releaseObject(second);
    releaseObject(card);
    releaseObject(root);
    if (!r->hr && !r->device)
      r->hr = (Status)0x80004005;
  }
  dlclose(d);
  return 0;
}
// Prefix of the macdrv_functions ABI as exported by winemac.so.
typedef struct {
  void *hwnd, *window, *view, *client;
} WindowData;
typedef struct {
  void (*init)(int);
  WindowData *(*get)(void *);
  void (*release)(WindowData *);
  void *(*window)(void *, int);
  void *(*createDevice)(void);
  void (*releaseDevice)(void *);
  void *(*make)(void *, void *);
  void *(*layer)(void *);
  void (*drop)(void *);
} MacDriver;
static MTLPixelFormat pixelFormat(uint32_t format) {
  switch (format) {
  case 28:
  case 29:
    return MTLPixelFormatRGBA8Unorm;
  case 87:
  case 88:
  case 91:
  case 93:
    return MTLPixelFormatBGRA8Unorm;
  case 24:
    return MTLPixelFormatRGB10A2Unorm;
  default:
    return MTLPixelFormatInvalid;
  }
}
static const char shader[] =
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "struct V {float4 pos [[position]];float2 uv;};\n"
    "vertex V screen(uint n [[vertex_id]]) {float2 u=float2((n<<1)&2,n&2);return {float4(u*float2(2,-2)+float2(-1,1),0,1),u};}\n"
    "fragment half4 display(V v [[stage_in]],texture2d<half> image [[texture(0)]]) {"
    "constexpr sampler s(coord::normalized,address::clamp_to_edge,filter::nearest);"
    "return half4(image.sample(s,v.uv).rgb,1.0h);}\n";
@interface HSRMetalDisplay : NSObject {
  MacDriver *mac;
  void *view;
  id<MTLDevice> gpu;
  CAMetalLayer *layer;
  id<MTLCommandQueue> queue;
  id<MTLRenderPipelineState> pipeline;

  id<MTLTexture> texture[3];
  id<MTLCommandBuffer> inflight[3];
  uint32_t frame;
}
- (BOOL)open:(DisplayRequest *)r;
- (Status)show:(DisplayRequest *)r;
- (void)finish;
- (Status)retire:(uint32_t)i;
- (Status)import:(DisplayRequest *)r;
@end
@implementation HSRMetalDisplay
- (BOOL)open:(DisplayRequest *)r {
  mac = (MacDriver *)dlsym(RTLD_DEFAULT, "macdrv_functions");
  gpu = MTLCreateSystemDefaultDevice();
  if (!mac || !gpu || !mac->get || !mac->release || !mac->make || !mac->layer || !mac->drop)
    return NO;
  queue = [gpu newCommandQueue];
  queue.label = @"D3DMetal 4 presentation";
  NSError *err = nil;
  id<MTLLibrary> lib = [gpu newLibraryWithSource:[NSString stringWithUTF8String:shader]
                                         options:nil
                                           error:&err];
  if (!lib) {
    fprintf(stderr, "[MetalFactory] shader %s\n", err.localizedDescription.UTF8String);
    return NO;
  }
  MTLRenderPipelineDescriptor *desc = [MTLRenderPipelineDescriptor new];
  desc.vertexFunction = [lib newFunctionWithName:@"screen"];
  desc.fragmentFunction = [lib newFunctionWithName:@"display"];
  desc.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
  pipeline = [gpu newRenderPipelineStateWithDescriptor:desc error:&err];
  if (!pipeline || !queue) {
    fprintf(stderr, "[MetalFactory] pipeline %s\n", err.localizedDescription.UTF8String);
    return NO;
  }
  WindowData *w = mac->get(r->window);
  if (!w)
    return NO;
  if (w->client)
    view = mac->make(w->client, (__bridge void *)gpu);
  if (view)
    layer = (__bridge CAMetalLayer *)mac->layer(view);
  mac->release(w);
  if (!view || !layer)
    return NO;
  layer.device = gpu;
  layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
  layer.framebufferOnly = YES;
  layer.opaque = YES;
  layer.allowsNextDrawableTimeout = YES;
  layer.maximumDrawableCount = r->pool == 2 ? 2 : 3;
  fprintf(stderr, "[MetalFactory] queue display=%lu measure=%d\n",
          (unsigned long)layer.maximumDrawableCount, r->flags & 1);
  layer.drawableSize = CGSizeMake(r->width, r->height);
  fprintf(stderr, "[MetalFactory] GPU=%s view=%ux%u source=%u\n", gpu.name.UTF8String, r->width,
          r->height, r->format);
  return YES;
}
- (Status)retire:(uint32_t)i {
  if (i >= 3)
    return (Status)0x80070057;
  [inflight[i] waitUntilCompleted];
  BOOL failed = inflight[i] && inflight[i].status == MTLCommandBufferStatusError;
  if (failed)
    fprintf(stderr, "[MetalFactory] GPU error %s\n", inflight[i].error.localizedDescription.UTF8String);
  inflight[i] = nil;
  return failed ? (Status)0x887a0005 : 0;
}
- (Status)import:(DisplayRequest *)r {
  if (r->slot >= 3 || !r->resource || inflight[r->slot])
    return (Status)0x80070057;
  void *framework = loadedProvider();
  id<MTLTexture> t = openFrame(framework, gpu, r->resource, r->width, r->height);
  r->resource = NULL;
  if (framework)
    dlclose(framework);
  MTLPixelFormat fmt = pixelFormat(r->format);
  if (!t || !fmt || !(t.usage & MTLTextureUsageShaderRead))
    return (Status)0x887a0004;
  if (t.pixelFormat != fmt)
    t = [t newTextureViewWithPixelFormat:fmt];
  if (!t)
    return (Status)0x887a0004;
  texture[r->slot] = t;
  if (!r->slot)
    fprintf(stderr, "[MetalFactory] shared image %ux%u format=%lu\n", r->width, r->height,
            (unsigned long)t.pixelFormat);
  return 0;
}
- (void)finish {
  for (int i = 0; i < 3; i++) {
    [self retire:i];
    texture[i] = nil;
  }
}
- (void)dealloc {
  [self finish];
  if (view && mac)
    mac->drop(view);
}
- (Status)show:(DisplayRequest *)r {
  const unsigned i = r->slot;
  if (i >= 3 || !texture[i] || inflight[i])
    return (Status)0x887a0001;
  size_t width = r->width, height = r->height;
  const double entered = CACurrentMediaTime() - (double)r->elapsed_ns / 1.e9;
  uint64_t start = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
  if (!CGSizeEqualToSize(layer.drawableSize, CGSizeMake(width, height)))
    layer.drawableSize = CGSizeMake(width, height);
  if (layer.displaySyncEnabled != !!r->sync)
    layer.displaySyncEnabled = !!r->sync;
  id<CAMetalDrawable> drawable = [layer nextDrawable];
  r->drawable_ns = clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - start;
  if (!drawable) {
    return 0x087a0001;
  }
  id<MTLCommandBuffer> cmd = [queue commandBuffer];
  MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
  pass.colorAttachments[0].texture = drawable.texture;
  pass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
  pass.colorAttachments[0].storeAction = MTLStoreActionStore;
  id<MTLRenderCommandEncoder> enc = [cmd renderCommandEncoderWithDescriptor:pass];
  if (!enc) {
    return (Status)0x80004005;
  }
  [enc setRenderPipelineState:pipeline];
  [enc setFragmentTexture:texture[i] atIndex:0];
  [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
  [enc endEncoding];
  const BOOL trace = r->flags & 1;
  if (trace) {
    // Only the diagnostic launch collects timing. presentedTime==0 means
    // no presentation was confirmed and is never included in latency means.
    const double sent = CACurrentMediaTime();
    const uint32_t number = frame + 1;
    [drawable addPresentedHandler:^(id<MTLDrawable> shown) {
      if (trace) {
        double seen = shown.presentedTime;
        fprintf(stderr, "[display] %u,%u,%.6f,%.3f,%.3f,%.3f\n", number, (unsigned)width, seen,
                seen > 0 ? 1000 * (seen - sent) : -1, seen > 0 ? 1000 * (seen - entered) : -1,
                1000 * (sent - entered));
      }
    }];
  }
  [cmd presentDrawable:drawable];
  [cmd commit];
  inflight[i] = cmd;
  r->serial = ++frame;
  return 0;
}
@end
static Status openDisplay(void *arg) {
  DisplayRequest *r = arg;
  if (!r || r->version != INTEROP_VERSION || r->token)
    return -1;
  @autoreleasepool {
    HSRMetalDisplay *p = [HSRMetalDisplay new];
    if ([p open:r]) {
      r->token = (__bridge_retained void *)p;
      r->hr = 0;
    } else
      r->hr = (Status)0x887a0004;
  }
  return 0;
}
static Status submitFrame(void *arg) {
  DisplayRequest *r = arg;
  if (!r || r->version != INTEROP_VERSION || !r->token)
    return -1;
  @autoreleasepool {
    r->hr = [(__bridge HSRMetalDisplay *)r->token show:r];
  }
  return 0;
}
static Status drain(void *arg) {
  DisplayRequest *r = arg;
  if (!r || r->version != INTEROP_VERSION || !r->token)
    return -1;
  @autoreleasepool {
    [(__bridge HSRMetalDisplay *)r->token finish];
    r->hr = 0;
  }
  return 0;
}
static Status retireSlot(void *arg) {
  DisplayRequest *r = arg;
  if (!r || r->version != INTEROP_VERSION || !r->token)
    return -1;
  @autoreleasepool {
    r->hr = [(__bridge HSRMetalDisplay *)r->token retire:r->slot];
  }
  return 0;
}
static Status importImage(void *arg) {
  DisplayRequest *r = arg;
  if (!r || r->version != INTEROP_VERSION || !r->token)
    return -1;
  @autoreleasepool {
    r->hr = [(__bridge HSRMetalDisplay *)r->token import:r];
  }
  return 0;
}
static Status closeDisplay(void *arg) {
  DisplayRequest *r = arg;
  if (!r || r->version != INTEROP_VERSION || !r->token)
    return -1;
  @autoreleasepool {
    HSRMetalDisplay *p = (__bridge_transfer HSRMetalDisplay *)r->token;
    r->token = NULL;
    [p finish];
    r->hr = 0;
  }
  return 0;
}
typedef Status (*Entry)(void *);
__attribute__((visibility("default"))) const Entry __wine_unix_call_funcs[] = {
    buildDevice, openDisplay, submitFrame, closeDisplay, drain, retireSlot, importImage};
