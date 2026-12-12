#if defined(_WIN32)

#include "night_internal.h"
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#define SAFE_RELEASE(resource) \
    do { if (resource) { (resource)->lpVtbl->Release(resource); (resource) = NULL; } } while (0)

static IDXGISwapChain* g_swap_chain;
static ID3D11Device* g_device;
static ID3D11DeviceContext* g_context;
static ID3D11Texture2D* g_frame_texture;
static ID3D11ShaderResourceView* g_frame_view;
static ID3D11Texture2D* g_overlay_texture;
static ID3D11ShaderResourceView* g_overlay_view;
static ID3D11RenderTargetView* g_render_target;
static ID3D11Texture2D* g_scene_texture;
static ID3D11ShaderResourceView* g_scene_view;
static ID3D11RenderTargetView* g_scene_render_target;
static ID3D11Texture2D* g_rain_texture;
static ID3D11ShaderResourceView* g_rain_view;
static ID3D11RenderTargetView* g_rain_render_target;
static ID3D11Texture2D* g_depth_texture;
static ID3D11DepthStencilView* g_depth_view;
static ID3D11VertexShader* g_vertex_shader;
static ID3D11PixelShader* g_pixel_shader;
static ID3D11PixelShader* g_fxaa_pixel_shader;
static ID3D11PixelShader* g_rain_pixel_shader;
static ID3D11VertexShader* g_pbr_vertex_shader;
static ID3D11PixelShader* g_pbr_pixel_shader;
static ID3D11VertexShader* g_shadow_vertex_shader;
static ID3D11InputLayout* g_pbr_input_layout;
static ID3D11InputLayout* g_shadow_input_layout;
static ID3D11Buffer* g_pbr_vertex_buffer;
static ID3D11Buffer* g_pbr_constants;
static ID3D11Buffer* g_shadow_constants;
static ID3D11Buffer* g_rain_constants;
static UINT g_pbr_vertex_capacity;
static ID3D11SamplerState* g_sampler;
static ID3D11SamplerState* g_fxaa_sampler;
static ID3D11SamplerState* g_shadow_sampler;
static ID3D11RasterizerState* g_rasterizer;
static ID3D11DepthStencilState* g_depth_state;
static ID3D11DepthStencilState* g_overlay_depth_state;
static ID3D11BlendState* g_overlay_blend_state;
static ID3D11Texture2D* g_shadow_texture;
static ID3D11ShaderResourceView* g_shadow_view;
static ID3D11DepthStencilView* g_shadow_depth_view;
static bool g_reported_present_error;
static int32_t g_back_buffer_width;
static int32_t g_back_buffer_height;

typedef struct NightPBRConstants {
    NightMat4 view_projection;
    NightMat4 light_view_projection;
    float camera_position[4];
    float light_direction_intensity[4];
    float light_color[4];
    float raytraced_shadows[4];
    float fog_color[4];
    float fog_parameters[4];
} NightPBRConstants;

typedef struct NightShadowConstants {
    NightMat4 light_view_projection;
} NightShadowConstants;

typedef struct NightRainConstants {
    float time_seconds;
    float intensity;
    float screen_size[2];
} NightRainConstants;

static void dx11_shutdown(void);

static bool dx11_shader_path(const wchar_t* name, wchar_t* path) {
    HMODULE module = NULL;
    DWORD flags = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                  GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
    if (!GetModuleHandleExW(flags, (LPCWSTR)(const void*)&g_device, &module)) {
        fprintf(stderr, "[NightFramework] Could not locate the DirectX backend module.\n");
        return false;
    }

    wchar_t module_path[MAX_PATH];
    DWORD length = GetModuleFileNameW(module, module_path, MAX_PATH);
    if (!length || length >= MAX_PATH) {
        fprintf(stderr, "[NightFramework] Could not read the DirectX backend path.\n");
        return false;
    }
    wchar_t* separator = wcsrchr(module_path, L'\\');
    if (!separator) {
        fprintf(stderr, "[NightFramework] Invalid DirectX backend path.\n");
        return false;
    }
    *separator = L'\0';
    if (swprintf_s(path, MAX_PATH, L"%s\\runtime\\shaders\\%s",
                   module_path, name) < 0) {
        fprintf(stderr, "[NightFramework] DirectX shader path is too long.\n");
        return false;
    }
    return true;
}

static bool dx11_compile_shader(const wchar_t* path, const char* profile,
                                ID3DBlob** bytecode) {
    ID3DBlob* errors = NULL;
    HRESULT hr = D3DCompileFromFile(
        path, NULL, D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", profile,
        D3DCOMPILE_ENABLE_STRICTNESS, 0, bytecode, &errors);
    if (FAILED(hr)) {
        if (errors) {
            fprintf(stderr, "[NightFramework] DirectX shader compilation failed:\n%.*s\n",
                    (int)ID3D10Blob_GetBufferSize(errors),
                    (const char*)ID3D10Blob_GetBufferPointer(errors));
        } else {
            fprintf(stderr, "[NightFramework] DirectX shader compilation failed (0x%08lx).\n",
                    (unsigned long)hr);
        }
        SAFE_RELEASE(errors);
        return false;
    }
    SAFE_RELEASE(errors);
    return true;
}

static bool dx11_create_pbr_pipeline(void) {
    wchar_t vertex_path[MAX_PATH];
    wchar_t pixel_path[MAX_PATH];
    wchar_t shadow_path[MAX_PATH];
    if (!dx11_shader_path(L"pbr_vs.hlsl", vertex_path) ||
        !dx11_shader_path(L"pbr_ps.hlsl", pixel_path) ||
        !dx11_shader_path(L"pbr_shadow_vs.hlsl", shadow_path)) {
        return false;
    }

    ID3DBlob* vertex_code = NULL;
    ID3DBlob* pixel_code = NULL;
    ID3DBlob* shadow_code = NULL;
    HRESULT hr = S_OK;
    if (!dx11_compile_shader(vertex_path, "vs_5_0", &vertex_code) ||
        !dx11_compile_shader(pixel_path, "ps_5_0", &pixel_code) ||
        !dx11_compile_shader(shadow_path, "vs_5_0", &shadow_code)) {
        SAFE_RELEASE(vertex_code);
        SAFE_RELEASE(pixel_code);
        SAFE_RELEASE(shadow_code);
        return false;
    }

    hr = ID3D11Device_CreateVertexShader(
        g_device, ID3D10Blob_GetBufferPointer(vertex_code),
        ID3D10Blob_GetBufferSize(vertex_code), NULL, &g_pbr_vertex_shader);
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreatePixelShader(
            g_device, ID3D10Blob_GetBufferPointer(pixel_code),
            ID3D10Blob_GetBufferSize(pixel_code), NULL, &g_pbr_pixel_shader);
    }
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreateVertexShader(
            g_device, ID3D10Blob_GetBufferPointer(shadow_code),
            ID3D10Blob_GetBufferSize(shadow_code), NULL, &g_shadow_vertex_shader);
    }
    if (SUCCEEDED(hr)) {
        static const D3D11_INPUT_ELEMENT_DESC pbr_elements[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,
             (UINT)offsetof(NightPBRVertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,
             (UINT)offsetof(NightPBRVertex, normal), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
             (UINT)offsetof(NightPBRVertex, base_color), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,
             (UINT)offsetof(NightPBRVertex, metallic), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0,
             (UINT)offsetof(NightPBRVertex, ray_visibility), D3D11_INPUT_PER_VERTEX_DATA, 0}
        };
        hr = ID3D11Device_CreateInputLayout(
            g_device, pbr_elements, (UINT)(sizeof(pbr_elements) / sizeof(pbr_elements[0])),
            ID3D10Blob_GetBufferPointer(vertex_code),
            ID3D10Blob_GetBufferSize(vertex_code), &g_pbr_input_layout);
    }
    if (SUCCEEDED(hr)) {
        static const D3D11_INPUT_ELEMENT_DESC shadow_elements[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,
             (UINT)offsetof(NightPBRVertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0}
        };
        hr = ID3D11Device_CreateInputLayout(
            g_device, shadow_elements, 1, ID3D10Blob_GetBufferPointer(shadow_code),
            ID3D10Blob_GetBufferSize(shadow_code), &g_shadow_input_layout);
    }
    SAFE_RELEASE(vertex_code);
    SAFE_RELEASE(pixel_code);
    SAFE_RELEASE(shadow_code);
    if (FAILED(hr)) {
        fprintf(stderr, "[NightFramework] Could not create the DirectX PBR shaders (0x%08lx).\n",
                (unsigned long)hr);
        return false;
    }

    D3D11_BUFFER_DESC buffer_desc;
    memset(&buffer_desc, 0, sizeof(buffer_desc));
    buffer_desc.ByteWidth = (UINT)sizeof(NightPBRConstants);
    buffer_desc.Usage = D3D11_USAGE_DEFAULT;
    buffer_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    hr = ID3D11Device_CreateBuffer(g_device, &buffer_desc, NULL, &g_pbr_constants);
    if (SUCCEEDED(hr)) {
        buffer_desc.ByteWidth = (UINT)sizeof(NightShadowConstants);
        hr = ID3D11Device_CreateBuffer(g_device, &buffer_desc, NULL, &g_shadow_constants);
    }
    if (FAILED(hr)) {
        fprintf(stderr, "[NightFramework] Could not create the DirectX PBR constant buffers (0x%08lx).\n",
                (unsigned long)hr);
        return false;
    }
    return true;
}

static bool dx11_create_pipeline(void) {
    wchar_t vertex_path[MAX_PATH];
    wchar_t pixel_path[MAX_PATH];
    wchar_t fxaa_path[MAX_PATH];
    wchar_t rain_path[MAX_PATH];
    if (!dx11_shader_path(L"fullscreen_vs.hlsl", vertex_path) ||
        !dx11_shader_path(L"framebuffer_ps.hlsl", pixel_path) ||
        !dx11_shader_path(L"fxaa_ps.hlsl", fxaa_path) ||
        !dx11_shader_path(L"rain_ps.hlsl", rain_path)) {
        return false;
    }

    ID3DBlob* vertex_code = NULL;
    ID3DBlob* pixel_code = NULL;
    ID3DBlob* fxaa_code = NULL;
    ID3DBlob* rain_code = NULL;
    HRESULT hr = S_OK;
    if (!dx11_compile_shader(vertex_path, "vs_5_0", &vertex_code) ||
        !dx11_compile_shader(pixel_path, "ps_5_0", &pixel_code) ||
        !dx11_compile_shader(fxaa_path, "ps_5_0", &fxaa_code) ||
        !dx11_compile_shader(rain_path, "ps_5_0", &rain_code)) {
        SAFE_RELEASE(vertex_code);
        SAFE_RELEASE(pixel_code);
        SAFE_RELEASE(fxaa_code);
        SAFE_RELEASE(rain_code);
        return false;
    }

    hr = ID3D11Device_CreateVertexShader(
        g_device, ID3D10Blob_GetBufferPointer(vertex_code),
        ID3D10Blob_GetBufferSize(vertex_code), NULL, &g_vertex_shader);
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreatePixelShader(
            g_device, ID3D10Blob_GetBufferPointer(pixel_code),
            ID3D10Blob_GetBufferSize(pixel_code), NULL, &g_pixel_shader);
    }
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreatePixelShader(
            g_device, ID3D10Blob_GetBufferPointer(fxaa_code),
            ID3D10Blob_GetBufferSize(fxaa_code), NULL, &g_fxaa_pixel_shader);
    }
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreatePixelShader(
            g_device, ID3D10Blob_GetBufferPointer(rain_code),
            ID3D10Blob_GetBufferSize(rain_code), NULL, &g_rain_pixel_shader);
    }
    SAFE_RELEASE(vertex_code);
    SAFE_RELEASE(pixel_code);
    SAFE_RELEASE(fxaa_code);
    SAFE_RELEASE(rain_code);
    if (FAILED(hr)) {
        fprintf(stderr, "[NightFramework] Could not create the DirectX shaders (0x%08lx).\n",
                (unsigned long)hr);
        return false;
    }

    D3D11_SAMPLER_DESC sampler_desc;
    memset(&sampler_desc, 0, sizeof(sampler_desc));
    sampler_desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sampler_desc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_desc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
    sampler_desc.MaxAnisotropy = 1;
    sampler_desc.MaxLOD = D3D11_FLOAT32_MAX;
    hr = ID3D11Device_CreateSamplerState(g_device, &sampler_desc, &g_sampler);
    if (FAILED(hr)) {
        fprintf(stderr, "[NightFramework] Could not create the DirectX sampler (0x%08lx).\n",
                (unsigned long)hr);
        return false;
    }

    sampler_desc.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    hr = ID3D11Device_CreateSamplerState(g_device, &sampler_desc, &g_fxaa_sampler);
    if (FAILED(hr)) {
        fprintf(stderr, "[NightFramework] Could not create the FXAA sampler (0x%08lx).\n",
                (unsigned long)hr);
        return false;
    }

    D3D11_BUFFER_DESC rain_buffer_desc;
    memset(&rain_buffer_desc, 0, sizeof(rain_buffer_desc));
    rain_buffer_desc.ByteWidth = (UINT)sizeof(NightRainConstants);
    rain_buffer_desc.Usage = D3D11_USAGE_DEFAULT;
    rain_buffer_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    hr = ID3D11Device_CreateBuffer(
        g_device, &rain_buffer_desc, NULL, &g_rain_constants);
    if (FAILED(hr)) {
        fprintf(stderr, "[NightFramework] Could not create the rain shader constants (0x%08lx).\n",
                (unsigned long)hr);
        return false;
    }

    D3D11_RASTERIZER_DESC rasterizer_desc;
    memset(&rasterizer_desc, 0, sizeof(rasterizer_desc));
    rasterizer_desc.FillMode = D3D11_FILL_SOLID;
    rasterizer_desc.CullMode = D3D11_CULL_NONE;
    rasterizer_desc.DepthClipEnable = TRUE;
    hr = ID3D11Device_CreateRasterizerState(
        g_device, &rasterizer_desc, &g_rasterizer);
    if (FAILED(hr)) {
        fprintf(stderr, "[NightFramework] Could not create the DirectX rasterizer (0x%08lx).\n",
                (unsigned long)hr);
        return false;
    }
    return true;
}

static void dx11_release_targets(void) {
    if (g_context) {
        ID3D11DeviceContext_OMSetRenderTargets(g_context, 0, NULL, NULL);
        ID3D11ShaderResourceView* no_view = NULL;
        ID3D11DeviceContext_PSSetShaderResources(g_context, 0, 1, &no_view);
    }
    SAFE_RELEASE(g_depth_view);
    SAFE_RELEASE(g_depth_texture);
    SAFE_RELEASE(g_rain_render_target);
    SAFE_RELEASE(g_rain_view);
    SAFE_RELEASE(g_rain_texture);
    SAFE_RELEASE(g_scene_render_target);
    SAFE_RELEASE(g_scene_view);
    SAFE_RELEASE(g_scene_texture);
    SAFE_RELEASE(g_render_target);
    SAFE_RELEASE(g_overlay_view);
    SAFE_RELEASE(g_overlay_texture);
    SAFE_RELEASE(g_frame_view);
    SAFE_RELEASE(g_frame_texture);
}

static bool dx11_create_shadow_target(void) {
    D3D11_TEXTURE2D_DESC texture_desc;
    memset(&texture_desc, 0, sizeof(texture_desc));
    texture_desc.Width = 2048;
    texture_desc.Height = 2048;
    texture_desc.MipLevels = 1;
    texture_desc.ArraySize = 1;
    texture_desc.Format = DXGI_FORMAT_R32_TYPELESS;
    texture_desc.SampleDesc.Count = 1;
    texture_desc.Usage = D3D11_USAGE_DEFAULT;
    texture_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    HRESULT hr = ID3D11Device_CreateTexture2D(
        g_device, &texture_desc, NULL, &g_shadow_texture);
    if (SUCCEEDED(hr)) {
        D3D11_DEPTH_STENCIL_VIEW_DESC depth_desc;
        memset(&depth_desc, 0, sizeof(depth_desc));
        depth_desc.Format = DXGI_FORMAT_D32_FLOAT;
        depth_desc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        hr = ID3D11Device_CreateDepthStencilView(
            g_device, (ID3D11Resource*)g_shadow_texture, &depth_desc,
            &g_shadow_depth_view);
    }
    if (SUCCEEDED(hr)) {
        D3D11_SHADER_RESOURCE_VIEW_DESC view_desc;
        memset(&view_desc, 0, sizeof(view_desc));
        view_desc.Format = DXGI_FORMAT_R32_FLOAT;
        view_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        view_desc.Texture2D.MipLevels = 1;
        hr = ID3D11Device_CreateShaderResourceView(
            g_device, (ID3D11Resource*)g_shadow_texture, &view_desc, &g_shadow_view);
    }
    if (FAILED(hr)) {
        fprintf(stderr, "[NightFramework] Could not create the DirectX shadow map (0x%08lx).\n",
                (unsigned long)hr);
        return false;
    }
    return true;
}

static bool dx11_create_pbr_states(void) {
    D3D11_DEPTH_STENCIL_DESC depth_desc;
    memset(&depth_desc, 0, sizeof(depth_desc));
    depth_desc.DepthEnable = TRUE;
    depth_desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depth_desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    HRESULT hr = ID3D11Device_CreateDepthStencilState(
        g_device, &depth_desc, &g_depth_state);
    if (FAILED(hr)) return false;

    depth_desc.DepthEnable = FALSE;
    depth_desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    hr = ID3D11Device_CreateDepthStencilState(
        g_device, &depth_desc, &g_overlay_depth_state);
    if (FAILED(hr)) return false;

    D3D11_BLEND_DESC blend_desc;
    memset(&blend_desc, 0, sizeof(blend_desc));
    blend_desc.RenderTarget[0].BlendEnable = TRUE;
    blend_desc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blend_desc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blend_desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blend_desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blend_desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blend_desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blend_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    hr = ID3D11Device_CreateBlendState(
        g_device, &blend_desc, &g_overlay_blend_state);
    if (FAILED(hr)) return false;

    D3D11_SAMPLER_DESC shadow_sampler_desc;
    memset(&shadow_sampler_desc, 0, sizeof(shadow_sampler_desc));
    shadow_sampler_desc.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    shadow_sampler_desc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    shadow_sampler_desc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    shadow_sampler_desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    shadow_sampler_desc.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    shadow_sampler_desc.MinLOD = 0.0f;
    shadow_sampler_desc.MaxLOD = 0.0f;
    hr = ID3D11Device_CreateSamplerState(
        g_device, &shadow_sampler_desc, &g_shadow_sampler);
    return SUCCEEDED(hr);
}

static bool dx11_create_targets(int32_t width, int32_t height) {
    ID3D11Texture2D* back_buffer = NULL;
    HRESULT hr = IDXGISwapChain_GetBuffer(
        g_swap_chain, 0, &IID_ID3D11Texture2D, (void**)&back_buffer);
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreateRenderTargetView(
            g_device, (ID3D11Resource*)back_buffer, NULL, &g_render_target);
    }
    SAFE_RELEASE(back_buffer);
    if (FAILED(hr)) {
        fprintf(stderr, "[NightFramework] Could not create the DirectX render target (0x%08lx).\n",
                (unsigned long)hr);
        return false;
    }

    D3D11_TEXTURE2D_DESC texture_desc;
    memset(&texture_desc, 0, sizeof(texture_desc));
    texture_desc.Width = (UINT)width;
    texture_desc.Height = (UINT)height;
    texture_desc.MipLevels = 1;
    texture_desc.ArraySize = 1;
    texture_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texture_desc.SampleDesc.Count = 1;
    texture_desc.Usage = D3D11_USAGE_DEFAULT;
    texture_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    hr = ID3D11Device_CreateTexture2D(
        g_device, &texture_desc, NULL, &g_frame_texture);
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreateShaderResourceView(
            g_device, (ID3D11Resource*)g_frame_texture, NULL, &g_frame_view);
    }
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreateTexture2D(
            g_device, &texture_desc, NULL, &g_overlay_texture);
    }
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreateShaderResourceView(
            g_device, (ID3D11Resource*)g_overlay_texture, NULL, &g_overlay_view);
    }
    if (SUCCEEDED(hr)) {
        texture_desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        hr = ID3D11Device_CreateTexture2D(
            g_device, &texture_desc, NULL, &g_scene_texture);
    }
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreateShaderResourceView(
            g_device, (ID3D11Resource*)g_scene_texture, NULL, &g_scene_view);
    }
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreateRenderTargetView(
            g_device, (ID3D11Resource*)g_scene_texture, NULL,
            &g_scene_render_target);
    }
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreateTexture2D(
            g_device, &texture_desc, NULL, &g_rain_texture);
    }
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreateShaderResourceView(
            g_device, (ID3D11Resource*)g_rain_texture, NULL, &g_rain_view);
    }
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreateRenderTargetView(
            g_device, (ID3D11Resource*)g_rain_texture, NULL,
            &g_rain_render_target);
    }
    if (SUCCEEDED(hr)) {
        texture_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        texture_desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        hr = ID3D11Device_CreateTexture2D(
            g_device, &texture_desc, NULL, &g_depth_texture);
    }
    if (SUCCEEDED(hr)) {
        hr = ID3D11Device_CreateDepthStencilView(
            g_device, (ID3D11Resource*)g_depth_texture, NULL, &g_depth_view);
    }
    if (FAILED(hr)) {
        fprintf(stderr, "[NightFramework] Could not create DirectX presentation targets (0x%08lx).\n",
                (unsigned long)hr);
        dx11_release_targets();
        return false;
    }
    return true;
}

static bool dx11_init(void* native_window, int32_t width, int32_t height, bool vsync) {
    if (!native_window || width <= 0 || height <= 0) return false;

    DXGI_SWAP_CHAIN_DESC desc;
    memset(&desc, 0, sizeof(desc));
    desc.BufferCount = 2;
    desc.BufferDesc.Width = (UINT)width;
    desc.BufferDesc.Height = (UINT)height;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferDesc.RefreshRate.Numerator = 60;
    desc.BufferDesc.RefreshRate.Denominator = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = (HWND)native_window;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION,
        &desc, &g_swap_chain, &g_device, NULL, &g_context);
    if (FAILED(hr)) {
        SAFE_RELEASE(g_context);
        SAFE_RELEASE(g_device);
        SAFE_RELEASE(g_swap_chain);
        hr = D3D11CreateDeviceAndSwapChain(
            NULL, D3D_DRIVER_TYPE_WARP, NULL, 0, NULL, 0, D3D11_SDK_VERSION,
            &desc, &g_swap_chain, &g_device, NULL, &g_context);
    }
    if (FAILED(hr)) {
        fprintf(stderr, "[NightFramework] DirectX 11 device creation failed (0x%08lx).\n",
                (unsigned long)hr);
        dx11_shutdown();
        return false;
    }

    if (!dx11_create_pipeline() || !dx11_create_pbr_pipeline() ||
        !dx11_create_pbr_states() || !dx11_create_shadow_target() ||
        !dx11_create_targets(width, height)) {
        dx11_shutdown();
        return false;
    }
    bool dxr_ready = night_dxr_shadows_initialize();
    if (g_night.config.enable_ray_traced_shadows && !dxr_ready) {
        fprintf(stderr, "[NightFramework] DXR is unavailable; using rasterized PBR shadows.\n");
    }

    g_back_buffer_width = width;
    g_back_buffer_height = height;
    g_night.config.vsync = vsync;
    g_reported_present_error = false;
    return true;
}

static void dx11_shutdown(void) {
    night_dxr_shadows_shutdown();
    dx11_release_targets();
    SAFE_RELEASE(g_shadow_depth_view);
    SAFE_RELEASE(g_shadow_view);
    SAFE_RELEASE(g_shadow_texture);
    SAFE_RELEASE(g_overlay_blend_state);
    SAFE_RELEASE(g_overlay_depth_state);
    SAFE_RELEASE(g_depth_state);
    SAFE_RELEASE(g_fxaa_sampler);
    SAFE_RELEASE(g_rain_constants);
    SAFE_RELEASE(g_shadow_sampler);
    SAFE_RELEASE(g_rasterizer);
    SAFE_RELEASE(g_sampler);
    SAFE_RELEASE(g_shadow_constants);
    SAFE_RELEASE(g_pbr_constants);
    SAFE_RELEASE(g_pbr_vertex_buffer);
    g_pbr_vertex_capacity = 0;
    SAFE_RELEASE(g_shadow_input_layout);
    SAFE_RELEASE(g_pbr_input_layout);
    SAFE_RELEASE(g_shadow_vertex_shader);
    SAFE_RELEASE(g_pbr_pixel_shader);
    SAFE_RELEASE(g_pbr_vertex_shader);
    SAFE_RELEASE(g_pixel_shader);
    SAFE_RELEASE(g_rain_pixel_shader);
    SAFE_RELEASE(g_fxaa_pixel_shader);
    SAFE_RELEASE(g_vertex_shader);
    SAFE_RELEASE(g_context);
    SAFE_RELEASE(g_device);
    SAFE_RELEASE(g_swap_chain);
    g_back_buffer_width = 0;
    g_back_buffer_height = 0;
}

static void dx11_resize(int32_t width, int32_t height) {
    if (!g_swap_chain || width <= 0 || height <= 0) return;
    dx11_release_targets();
    g_back_buffer_width = 0;
    g_back_buffer_height = 0;

    HRESULT hr = IDXGISwapChain_ResizeBuffers(
        g_swap_chain, 0, (UINT)width, (UINT)height, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr)) {
        fprintf(stderr, "[NightFramework] DirectX 11 resize failed (0x%08lx).\n",
                (unsigned long)hr);
        return;
    }
    if (!dx11_create_targets(width, height)) return;
    g_back_buffer_width = width;
    g_back_buffer_height = height;
}

static NightMat4 dx11_light_view_projection(NightVec3 direction) {
    const float shadow_extent = 60.0f;
    const float shadow_near = 0.1f;
    const float shadow_far = 160.0f;
    NightVec3 center = g_night.cam_eye;
    NightVec3 eye = night_vec3_sub(center, night_vec3_scale(direction, 75.0f));
    NightVec3 up = fabsf(night_vec3_dot(direction, night_vec3(0.0f, 1.0f, 0.0f))) > 0.95f
        ? night_vec3(0.0f, 0.0f, 1.0f)
        : night_vec3(0.0f, 1.0f, 0.0f);
    NightMat4 view = night_mat4_look_at(eye, center, up);
    NightMat4 projection = {{0}};
    projection.m[0] = 1.0f / shadow_extent;
    projection.m[5] = 1.0f / shadow_extent;
    projection.m[10] = 1.0f / (shadow_near - shadow_far);
    projection.m[14] = shadow_near / (shadow_near - shadow_far);
    projection.m[15] = 1.0f;
    return night_mat4_mul(projection, view);
}

static bool dx11_update_pbr_vertex_buffer(void) {
    if (g_night.pbr_vertex_count == 0) return true;
    if (g_night.pbr_vertex_count > UINT_MAX / sizeof(NightPBRVertex)) {
        fprintf(stderr, "[NightFramework] PBR vertex queue exceeds DirectX buffer limits.\n");
        return false;
    }

    UINT required = (UINT)g_night.pbr_vertex_count;
    if (!g_pbr_vertex_buffer || required > g_pbr_vertex_capacity) {
        UINT capacity = g_pbr_vertex_capacity ? g_pbr_vertex_capacity : 36;
        while (capacity < required && capacity <= UINT_MAX / 2) capacity *= 2;
        if (capacity < required || capacity > UINT_MAX / sizeof(NightPBRVertex)) {
            capacity = required;
        }
        SAFE_RELEASE(g_pbr_vertex_buffer);
        D3D11_BUFFER_DESC desc;
        memset(&desc, 0, sizeof(desc));
        desc.ByteWidth = capacity * (UINT)sizeof(NightPBRVertex);
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        HRESULT hr = ID3D11Device_CreateBuffer(
            g_device, &desc, NULL, &g_pbr_vertex_buffer);
        if (FAILED(hr)) {
            fprintf(stderr, "[NightFramework] Could not allocate the DirectX PBR vertex buffer (0x%08lx).\n",
                    (unsigned long)hr);
            return false;
        }
        g_pbr_vertex_capacity = capacity;
    }

    D3D11_MAPPED_SUBRESOURCE mapped;
    HRESULT hr = ID3D11DeviceContext_Map(
        g_context, (ID3D11Resource*)g_pbr_vertex_buffer, 0,
        D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr)) {
        fprintf(stderr, "[NightFramework] Could not map the DirectX PBR vertex buffer (0x%08lx).\n",
                (unsigned long)hr);
        return false;
    }
    memcpy(mapped.pData, g_night.pbr_vertices,
           g_night.pbr_vertex_count * sizeof(NightPBRVertex));
    ID3D11DeviceContext_Unmap(
        g_context, (ID3D11Resource*)g_pbr_vertex_buffer, 0);
    return true;
}

static void dx11_draw_pbr(const D3D11_VIEWPORT* viewport) {
    if (!g_night.pbr_vertex_count) return;
    bool raytraced_shadows =
        g_night.config.enable_ray_traced_shadows &&
        night_dxr_shadows_supported() &&
        night_dxr_shadows_execute(g_night.pbr_vertices, g_night.pbr_vertex_count,
                                  g_night.directional_light.direction);
    if (!raytraced_shadows) {
        for (size_t i = 0; i < g_night.pbr_vertex_count; ++i) {
            g_night.pbr_vertices[i].ray_visibility = 1.0f;
        }
    }
    if (!dx11_update_pbr_vertex_buffer()) return;
    ID3D11RenderTargetView* render_target =
        g_night.config.antialiasing == NIGHT_ANTIALIASING_FXAA ||
        g_night.config.rain_intensity > 0.0f
            ? g_scene_render_target : g_render_target;

    NightPBRConstants constants;
    memset(&constants, 0, sizeof(constants));
    constants.view_projection = g_night.view_proj;
    constants.light_view_projection =
        dx11_light_view_projection(g_night.directional_light.direction);
    constants.camera_position[0] = g_night.cam_eye.x;
    constants.camera_position[1] = g_night.cam_eye.y;
    constants.camera_position[2] = g_night.cam_eye.z;
    constants.camera_position[3] = 1.0f;
    constants.light_direction_intensity[0] = g_night.directional_light.direction.x;
    constants.light_direction_intensity[1] = g_night.directional_light.direction.y;
    constants.light_direction_intensity[2] = g_night.directional_light.direction.z;
    constants.light_direction_intensity[3] = g_night.directional_light.intensity;
    constants.light_color[0] = (float)g_night.directional_light.color.r / 255.0f;
    constants.light_color[1] = (float)g_night.directional_light.color.g / 255.0f;
    constants.light_color[2] = (float)g_night.directional_light.color.b / 255.0f;
    constants.light_color[3] = 1.0f;
    constants.raytraced_shadows[0] = raytraced_shadows ? 1.0f : 0.0f;
    if (g_night.fog_enabled) {
        constants.fog_color[0] = (float)g_night.fog_color.r / 255.0f;
        constants.fog_color[1] = (float)g_night.fog_color.g / 255.0f;
        constants.fog_color[2] = (float)g_night.fog_color.b / 255.0f;
        constants.fog_color[3] = 1.0f;
        constants.fog_parameters[0] = g_night.fog_start;
        constants.fog_parameters[1] = g_night.fog_end;
        constants.fog_parameters[2] = 1.0f;
    }
    ID3D11DeviceContext_UpdateSubresource(
        g_context, (ID3D11Resource*)g_pbr_constants, 0, NULL, &constants, 0, 0);

    NightShadowConstants shadow_constants;
    shadow_constants.light_view_projection = constants.light_view_projection;
    ID3D11DeviceContext_UpdateSubresource(
        g_context, (ID3D11Resource*)g_shadow_constants, 0, NULL,
        &shadow_constants, 0, 0);

    D3D11_VIEWPORT shadow_viewport;
    shadow_viewport.TopLeftX = 0.0f;
    shadow_viewport.TopLeftY = 0.0f;
    shadow_viewport.Width = 2048.0f;
    shadow_viewport.Height = 2048.0f;
    shadow_viewport.MinDepth = 0.0f;
    shadow_viewport.MaxDepth = 1.0f;
    ID3D11DeviceContext_OMSetRenderTargets(
        g_context, 0, NULL, g_shadow_depth_view);
    ID3D11DeviceContext_ClearDepthStencilView(
        g_context, g_shadow_depth_view, D3D11_CLEAR_DEPTH, 1.0f, 0);
    ID3D11DeviceContext_RSSetViewports(g_context, 1, &shadow_viewport);
    ID3D11DeviceContext_RSSetState(g_context, g_rasterizer);
    ID3D11DeviceContext_OMSetDepthStencilState(g_context, g_depth_state, 0);
    ID3D11DeviceContext_IASetInputLayout(g_context, g_shadow_input_layout);
    ID3D11DeviceContext_IASetPrimitiveTopology(
        g_context, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    UINT stride = (UINT)sizeof(NightPBRVertex);
    UINT offset = 0;
    ID3D11DeviceContext_IASetVertexBuffers(
        g_context, 0, 1, &g_pbr_vertex_buffer, &stride, &offset);
    ID3D11DeviceContext_VSSetShader(g_context, g_shadow_vertex_shader, NULL, 0);
    ID3D11DeviceContext_VSSetConstantBuffers(
        g_context, 0, 1, &g_shadow_constants);
    ID3D11DeviceContext_PSSetShader(g_context, NULL, NULL, 0);
    ID3D11DeviceContext_Draw(g_context, (UINT)g_night.pbr_vertex_count, 0);

    ID3D11DeviceContext_OMSetRenderTargets(
        g_context, 1, &render_target, g_depth_view);
    ID3D11DeviceContext_RSSetViewports(g_context, 1, viewport);
    ID3D11DeviceContext_ClearDepthStencilView(
        g_context, g_depth_view, D3D11_CLEAR_DEPTH, 1.0f, 0);
    ID3D11DeviceContext_IASetInputLayout(g_context, g_pbr_input_layout);
    ID3D11DeviceContext_VSSetShader(g_context, g_pbr_vertex_shader, NULL, 0);
    ID3D11DeviceContext_PSSetShader(g_context, g_pbr_pixel_shader, NULL, 0);
    ID3D11DeviceContext_VSSetConstantBuffers(
        g_context, 0, 1, &g_pbr_constants);
    ID3D11DeviceContext_PSSetConstantBuffers(
        g_context, 0, 1, &g_pbr_constants);
    ID3D11DeviceContext_PSSetShaderResources(g_context, 0, 1, &g_shadow_view);
    ID3D11DeviceContext_PSSetSamplers(g_context, 1, 1, &g_shadow_sampler);
    ID3D11DeviceContext_Draw(g_context, (UINT)g_night.pbr_vertex_count, 0);

    ID3D11ShaderResourceView* no_view = NULL;
    ID3D11DeviceContext_PSSetShaderResources(g_context, 0, 1, &no_view);
    ID3D11DeviceContext_OMSetDepthStencilState(g_context, NULL, 0);
    ID3D11DeviceContext_OMSetRenderTargets(g_context, 1, &render_target, NULL);
}

static void dx11_present(const uint32_t* rgba_pixels, int32_t width, int32_t height) {
    if (!g_swap_chain || !g_context || !g_frame_texture || !g_render_target ||
        !rgba_pixels || width <= 0 || height <= 0 ||
        width != g_back_buffer_width || height != g_back_buffer_height) return;
    bool use_fxaa = g_night.config.antialiasing == NIGHT_ANTIALIASING_FXAA;
    bool use_rain = g_night.config.rain_intensity > 0.0f;
    ID3D11RenderTargetView* render_target =
        use_fxaa || use_rain ? g_scene_render_target : g_render_target;

    ID3D11DeviceContext_UpdateSubresource(
        g_context, (ID3D11Resource*)g_frame_texture, 0, NULL, rgba_pixels,
        (UINT)((size_t)width * sizeof(uint32_t)), 0);

    D3D11_VIEWPORT viewport;
    viewport.TopLeftX = 0.0f;
    viewport.TopLeftY = 0.0f;
    viewport.Width = (float)width;
    viewport.Height = (float)height;
    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;
    ID3D11DeviceContext_OMSetRenderTargets(g_context, 1, &render_target, NULL);
    ID3D11DeviceContext_RSSetViewports(g_context, 1, &viewport);
    ID3D11DeviceContext_RSSetState(g_context, g_rasterizer);
    ID3D11DeviceContext_IASetInputLayout(g_context, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(
        g_context, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(g_context, g_vertex_shader, NULL, 0);
    ID3D11DeviceContext_PSSetShader(g_context, g_pixel_shader, NULL, 0);
    ID3D11DeviceContext_PSSetShaderResources(g_context, 0, 1, &g_frame_view);
    ID3D11DeviceContext_PSSetSamplers(g_context, 0, 1, &g_sampler);
    ID3D11DeviceContext_Draw(g_context, 3, 0);

    dx11_draw_pbr(&viewport);

    if (g_night.overlay_framebuffer && g_overlay_texture && g_overlay_view) {
        ID3D11DeviceContext_UpdateSubresource(
            g_context, (ID3D11Resource*)g_overlay_texture, 0, NULL,
            g_night.overlay_framebuffer,
            (UINT)((size_t)width * sizeof(uint32_t)), 0);
        ID3D11DeviceContext_OMSetRenderTargets(g_context, 1, &render_target, NULL);
        ID3D11DeviceContext_OMSetDepthStencilState(
            g_context, g_overlay_depth_state, 0);
        ID3D11DeviceContext_OMSetBlendState(
            g_context, g_overlay_blend_state, NULL, 0xffffffffu);
        ID3D11DeviceContext_RSSetViewports(g_context, 1, &viewport);
        ID3D11DeviceContext_IASetInputLayout(g_context, NULL);
        ID3D11DeviceContext_VSSetShader(g_context, g_vertex_shader, NULL, 0);
        ID3D11DeviceContext_PSSetShader(g_context, g_pixel_shader, NULL, 0);
        ID3D11DeviceContext_PSSetShaderResources(g_context, 0, 1, &g_overlay_view);
        ID3D11DeviceContext_PSSetSamplers(g_context, 0, 1, &g_sampler);
        ID3D11DeviceContext_Draw(g_context, 3, 0);
        ID3D11DeviceContext_OMSetBlendState(g_context, NULL, NULL, 0xffffffffu);
        ID3D11DeviceContext_OMSetDepthStencilState(g_context, NULL, 0);
    }

    ID3D11ShaderResourceView* no_view = NULL;
    ID3D11DeviceContext_PSSetShaderResources(g_context, 0, 1, &no_view);
    ID3D11ShaderResourceView* postprocess_source = g_scene_view;
    if (use_rain) {
        NightRainConstants rain_constants;
        rain_constants.time_seconds = g_night.time_sec;
        rain_constants.intensity = g_night.config.rain_intensity;
        rain_constants.screen_size[0] = (float)width;
        rain_constants.screen_size[1] = (float)height;
        ID3D11DeviceContext_UpdateSubresource(
            g_context, (ID3D11Resource*)g_rain_constants, 0, NULL,
            &rain_constants, 0, 0);

        ID3D11RenderTargetView* rain_target =
            use_fxaa ? g_rain_render_target : g_render_target;
        ID3D11DeviceContext_OMSetRenderTargets(g_context, 1, &rain_target, NULL);
        ID3D11DeviceContext_IASetInputLayout(g_context, NULL);
        ID3D11DeviceContext_VSSetShader(g_context, g_vertex_shader, NULL, 0);
        ID3D11DeviceContext_PSSetShader(g_context, g_rain_pixel_shader, NULL, 0);
        ID3D11DeviceContext_PSSetShaderResources(g_context, 0, 1, &g_scene_view);
        ID3D11DeviceContext_PSSetSamplers(g_context, 0, 1, &g_fxaa_sampler);
        ID3D11DeviceContext_PSSetConstantBuffers(
            g_context, 0, 1, &g_rain_constants);
        ID3D11DeviceContext_Draw(g_context, 3, 0);
        ID3D11DeviceContext_PSSetShaderResources(g_context, 0, 1, &no_view);
        postprocess_source = g_rain_view;
    }
    if (use_fxaa) {
        ID3D11DeviceContext_OMSetRenderTargets(g_context, 1, &g_render_target, NULL);
        ID3D11DeviceContext_OMSetDepthStencilState(g_context, NULL, 0);
        ID3D11DeviceContext_IASetInputLayout(g_context, NULL);
        ID3D11DeviceContext_VSSetShader(g_context, g_vertex_shader, NULL, 0);
        ID3D11DeviceContext_PSSetShader(g_context, g_fxaa_pixel_shader, NULL, 0);
        ID3D11DeviceContext_PSSetShaderResources(
            g_context, 0, 1, &postprocess_source);
        ID3D11DeviceContext_PSSetSamplers(g_context, 0, 1, &g_fxaa_sampler);
        ID3D11DeviceContext_Draw(g_context, 3, 0);
        ID3D11DeviceContext_PSSetShaderResources(g_context, 0, 1, &no_view);
    }
    HRESULT hr = IDXGISwapChain_Present(
        g_swap_chain, g_night.config.vsync ? 1 : 0, 0);
    if (FAILED(hr) && !g_reported_present_error) {
        fprintf(stderr, "[NightFramework] DirectX 11 presentation failed (0x%08lx).\n",
                (unsigned long)hr);
        g_reported_present_error = true;
    }
}

static const NightBackendVTable g_dx11_backend = {
    NIGHT_BACKEND_DX11,
    "DirectX 11",
    dx11_init,
    dx11_shutdown,
    dx11_resize,
    dx11_present
};

const NightBackendVTable* night_backend_dx11_vt(void) {
    return &g_dx11_backend;
}

#else

const NightBackendVTable* night_backend_dx11_vt(void) {
    return NULL;
}

#endif
