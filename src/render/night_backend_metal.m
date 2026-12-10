#import "night_internal.h"
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <stdio.h>
#include <string.h>

static CAMetalLayer* g_layer;
static id<MTLDevice> g_device;
static id<MTLCommandQueue> g_command_queue;
static id<MTLTexture> g_frame_texture;
static id<MTLRenderPipelineState> g_pipeline;
static id<MTLSamplerState> g_sampler;
static int32_t g_texture_width;
static int32_t g_texture_height;

static NSString* const g_shader_source =
    @"#include <metal_stdlib>\n"
     @"using namespace metal;\n"
     @"struct NightVertexOutput { float4 position [[position]]; float2 uv; };\n"
     @"vertex NightVertexOutput night_vertex(uint vertex_id [[vertex_id]]) {\n"
     @"  float2 positions[3] = { float2(-1.0, 1.0), float2(3.0, 1.0), float2(-1.0, -3.0) };\n"
     @"  float2 position = positions[vertex_id];\n"
     @"  NightVertexOutput output;\n"
     @"  output.position = float4(position, 0.0, 1.0);\n"
     @"  output.uv = float2((position.x + 1.0) * 0.5, (1.0 - position.y) * 0.5);\n"
     @"  return output;\n"
     @"}\n"
     @"fragment float4 night_fragment(NightVertexOutput input [[stage_in]],\n"
     @"  texture2d<float> image [[texture(0)]], sampler image_sampler [[sampler(0)]]) {\n"
     @"  return image.sample(image_sampler, input.uv);\n"
     @"}\n";

static bool metal_create_frame_texture(int32_t width, int32_t height) {
    if (width <= 0 || height <= 0 || !g_device) return false;
    MTLTextureDescriptor* descriptor = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                    width:(NSUInteger)width
                                   height:(NSUInteger)height
                                mipmapped:NO];
    descriptor.usage = MTLTextureUsageShaderRead;
    descriptor.storageMode = MTLStorageModeShared;
    g_frame_texture = [g_device newTextureWithDescriptor:descriptor];
    if (!g_frame_texture) {
        fprintf(stderr, "[NightFramework] Metal could not allocate the framebuffer texture.\n");
        return false;
    }
    g_texture_width = width;
    g_texture_height = height;
    return true;
}

static bool metal_init(void* native_window, int32_t width, int32_t height, bool vsync) {
    (void)vsync;
    if (!native_window || width <= 0 || height <= 0) return false;
    g_layer = (__bridge CAMetalLayer*)native_window;
    g_device = g_layer.device ?: MTLCreateSystemDefaultDevice();
    if (!g_device) {
        fprintf(stderr, "[NightFramework] No Metal-compatible device is available.\n");
        return false;
    }
    g_layer.device = g_device;
    g_layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    g_layer.framebufferOnly = YES;
    g_layer.drawableSize = CGSizeMake(width, height);
    g_command_queue = [g_device newCommandQueue];
    if (!g_command_queue) {
        fprintf(stderr, "[NightFramework] Metal could not create a command queue.\n");
        return false;
    }

    NSError* error = nil;
    id<MTLLibrary> library = [g_device newLibraryWithSource:g_shader_source
                                                    options:nil
                                                      error:&error];
    if (!library) {
        fprintf(stderr, "[NightFramework] Metal shader compilation failed: %s\n",
                error.localizedDescription.UTF8String);
        return false;
    }
    id<MTLFunction> vertex = [library newFunctionWithName:@"night_vertex"];
    id<MTLFunction> fragment = [library newFunctionWithName:@"night_fragment"];
    if (!vertex || !fragment) {
        fprintf(stderr, "[NightFramework] Metal shader functions are missing.\n");
        return false;
    }

    MTLRenderPipelineDescriptor* pipeline_descriptor =
        [[MTLRenderPipelineDescriptor alloc] init];
    pipeline_descriptor.vertexFunction = vertex;
    pipeline_descriptor.fragmentFunction = fragment;
    pipeline_descriptor.colorAttachments[0].pixelFormat = g_layer.pixelFormat;
    g_pipeline = [g_device newRenderPipelineStateWithDescriptor:pipeline_descriptor
                                                           error:&error];
    if (!g_pipeline) {
        fprintf(stderr, "[NightFramework] Metal pipeline creation failed: %s\n",
                error.localizedDescription.UTF8String);
        return false;
    }

    MTLSamplerDescriptor* sampler_descriptor = [[MTLSamplerDescriptor alloc] init];
    sampler_descriptor.minFilter = MTLSamplerMinMagFilterNearest;
    sampler_descriptor.magFilter = MTLSamplerMinMagFilterNearest;
    sampler_descriptor.sAddressMode = MTLSamplerAddressModeClampToEdge;
    sampler_descriptor.tAddressMode = MTLSamplerAddressModeClampToEdge;
    g_sampler = [g_device newSamplerStateWithDescriptor:sampler_descriptor];
    if (!g_sampler || !metal_create_frame_texture(width, height)) {
        fprintf(stderr, "[NightFramework] Metal could not create the presentation resources.\n");
        return false;
    }
    return true;
}

static void metal_shutdown(void) {
    g_frame_texture = nil;
    g_sampler = nil;
    g_pipeline = nil;
    g_command_queue = nil;
    g_device = nil;
    g_layer = nil;
    g_texture_width = 0;
    g_texture_height = 0;
}

static void metal_resize(int32_t width, int32_t height) {
    if (!g_layer || width <= 0 || height <= 0) return;
    g_layer.drawableSize = CGSizeMake(width, height);
    if (width != g_texture_width || height != g_texture_height) {
        g_frame_texture = nil;
        metal_create_frame_texture(width, height);
    }
}

static void metal_present(const uint32_t* pixels, int32_t width, int32_t height) {
    if (!pixels || !g_layer || !g_command_queue || !g_pipeline ||
        width <= 0 || height <= 0) return;
    if (width != g_texture_width || height != g_texture_height) {
        metal_resize(width, height);
    }
    if (!g_frame_texture || width != g_texture_width || height != g_texture_height) return;

    [g_frame_texture replaceRegion:MTLRegionMake2D(0, 0, (NSUInteger)width, (NSUInteger)height)
                       mipmapLevel:0
                         withBytes:pixels
                       bytesPerRow:(NSUInteger)width * sizeof(uint32_t)];
    id<CAMetalDrawable> drawable = [g_layer nextDrawable];
    if (!drawable) return;

    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = drawable.texture;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLCommandBuffer> command_buffer = [g_command_queue commandBuffer];
    id<MTLRenderCommandEncoder> encoder =
        [command_buffer renderCommandEncoderWithDescriptor:pass];
    if (!command_buffer || !encoder) return;
    [encoder setRenderPipelineState:g_pipeline];
    [encoder setFragmentTexture:g_frame_texture atIndex:0];
    [encoder setFragmentSamplerState:g_sampler atIndex:0];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [encoder endEncoding];
    [command_buffer presentDrawable:drawable];
    [command_buffer commit];
}

static const NightBackendVTable g_metal_backend = {
    NIGHT_BACKEND_METAL,
    "Metal",
    metal_init,
    metal_shutdown,
    metal_resize,
    metal_present
};

const NightBackendVTable* night_backend_metal_vt(void) {
    return &g_metal_backend;
}
