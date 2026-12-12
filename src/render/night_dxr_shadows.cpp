#if defined(_WIN32)

#include "night_internal.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

struct DxrContext {
    ComPtr<ID3D12Device5> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList4> command_list;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12RootSignature> root_signature;
    ComPtr<ID3D12StateObject> state_object;
    ComPtr<ID3D12StateObjectProperties> state_properties;
    ComPtr<ID3D12Resource> shader_table;
    HANDLE fence_event = NULL;
    UINT64 fence_value = 0;
    bool ready = false;
};

DxrContext g_dxr;

bool create_buffer(uint64_t size, D3D12_HEAP_TYPE heap_type,
                   D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state,
                   ComPtr<ID3D12Resource>& resource) {
    D3D12_HEAP_PROPERTIES heap = {};
    heap.Type = heap_type;
    heap.CreationNodeMask = 1;
    heap.VisibleNodeMask = 1;
    D3D12_RESOURCE_DESC desc = {};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = size;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    desc.Flags = flags;
    return SUCCEEDED(g_dxr.device->CreateCommittedResource(
        &heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr,
        IID_PPV_ARGS(&resource)));
}

bool read_shader(std::vector<uint8_t>& bytes) {
    HMODULE module = nullptr;
    DWORD flags = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                  GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
    if (!GetModuleHandleExW(flags, reinterpret_cast<LPCWSTR>(
            reinterpret_cast<const void*>(&night_dxr_shadows_initialize)), &module)) {
        return false;
    }
    wchar_t module_path[MAX_PATH];
    DWORD length = GetModuleFileNameW(module, module_path, MAX_PATH);
    if (!length || length >= MAX_PATH) return false;
    wchar_t* separator = wcsrchr(module_path, L'\\');
    if (!separator) return false;
    *separator = L'\0';
    wchar_t path[MAX_PATH];
    if (swprintf_s(path, MAX_PATH, L"%s\\runtime\\shaders\\rt_shadows.dxil",
                   module_path) < 0) return false;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size;
    bool success = GetFileSizeEx(file, &size) && size.QuadPart > 0 &&
                   size.QuadPart <= 16 * 1024 * 1024;
    if (success) {
        bytes.resize(static_cast<size_t>(size.QuadPart));
        DWORD read = 0;
        success = ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()),
                           &read, nullptr) && read == static_cast<DWORD>(bytes.size());
    }
    CloseHandle(file);
    return success;
}

bool create_pipeline() {
    std::array<D3D12_ROOT_PARAMETER, 4> parameters = {};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    parameters[0].Descriptor.ShaderRegister = 0;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    parameters[1].Descriptor.ShaderRegister = 1;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    parameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
    parameters[2].Descriptor.ShaderRegister = 0;
    parameters[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    parameters[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[3].Constants.ShaderRegister = 0;
    parameters[3].Constants.Num32BitValues = 5;
    parameters[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    D3D12_ROOT_SIGNATURE_DESC root_desc = {};
    root_desc.NumParameters = static_cast<UINT>(parameters.size());
    root_desc.pParameters = parameters.data();
    root_desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;
    ComPtr<ID3DBlob> signature;
    ComPtr<ID3DBlob> errors;
    if (FAILED(D3D12SerializeRootSignature(&root_desc,
            D3D_ROOT_SIGNATURE_VERSION_1, &signature, &errors)) ||
        FAILED(g_dxr.device->CreateRootSignature(0, signature->GetBufferPointer(),
            signature->GetBufferSize(), IID_PPV_ARGS(&g_dxr.root_signature)))) {
        return false;
    }

    std::vector<uint8_t> shader;
    if (!read_shader(shader)) return false;
    D3D12_DXIL_LIBRARY_DESC library = {};
    library.DXILLibrary.pShaderBytecode = shader.data();
    library.DXILLibrary.BytecodeLength = shader.size();

    D3D12_HIT_GROUP_DESC hit_group = {};
    hit_group.HitGroupExport = L"HitGroup";
    hit_group.ClosestHitShaderImport = L"ClosestHit";
    hit_group.Type = D3D12_HIT_GROUP_TYPE_TRIANGLES;

    D3D12_RAYTRACING_SHADER_CONFIG shader_config = {};
    shader_config.MaxPayloadSizeInBytes = sizeof(uint32_t);
    shader_config.MaxAttributeSizeInBytes =
        D3D12_RAYTRACING_MAX_ATTRIBUTE_SIZE_IN_BYTES;
    D3D12_GLOBAL_ROOT_SIGNATURE global_root = {};
    global_root.pGlobalRootSignature = g_dxr.root_signature.Get();
    D3D12_RAYTRACING_PIPELINE_CONFIG pipeline_config = {};
    pipeline_config.MaxTraceRecursionDepth = 1;

    const wchar_t* shader_exports[] = {L"RayGen", L"Miss", L"HitGroup"};
    D3D12_SUBOBJECT_TO_EXPORTS_ASSOCIATION shader_config_association = {};
    shader_config_association.pSubobjectToAssociate = nullptr;
    shader_config_association.NumExports = static_cast<UINT>(
        sizeof(shader_exports) / sizeof(shader_exports[0]));
    shader_config_association.pExports = shader_exports;
    std::array<D3D12_STATE_SUBOBJECT, 6> subobjects = {};
    subobjects[0] = {D3D12_STATE_SUBOBJECT_TYPE_DXIL_LIBRARY, &library};
    subobjects[1] = {D3D12_STATE_SUBOBJECT_TYPE_HIT_GROUP, &hit_group};
    subobjects[2] = {D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_SHADER_CONFIG,
                     &shader_config};
    subobjects[3] = {D3D12_STATE_SUBOBJECT_TYPE_GLOBAL_ROOT_SIGNATURE,
                     &global_root};
    subobjects[4] = {D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_PIPELINE_CONFIG,
                     &pipeline_config};
    shader_config_association.pSubobjectToAssociate = &subobjects[2];
    subobjects[5] = {
        D3D12_STATE_SUBOBJECT_TYPE_SUBOBJECT_TO_EXPORTS_ASSOCIATION,
        &shader_config_association
    };
    D3D12_STATE_OBJECT_DESC state_desc = {};
    state_desc.Type = D3D12_STATE_OBJECT_TYPE_RAYTRACING_PIPELINE;
    state_desc.NumSubobjects = static_cast<UINT>(subobjects.size());
    state_desc.pSubobjects = subobjects.data();
    if (FAILED(g_dxr.device->CreateStateObject(
            &state_desc, IID_PPV_ARGS(&g_dxr.state_object))) ||
        FAILED(g_dxr.state_object.As(&g_dxr.state_properties))) {
        return false;
    }

    constexpr UINT64 record_size = D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES;
    constexpr UINT64 table_stride = D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT;
    if (!create_buffer(table_stride * 3, D3D12_HEAP_TYPE_UPLOAD,
            D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ,
            g_dxr.shader_table)) return false;
    void* mapped = nullptr;
    D3D12_RANGE no_read = {0, 0};
    if (FAILED(g_dxr.shader_table->Map(0, &no_read, &mapped))) return false;
    std::memset(mapped, 0, static_cast<size_t>(table_stride * 3));
    const wchar_t* exports[] = {L"RayGen", L"Miss", L"HitGroup"};
    for (size_t i = 0; i < 3; ++i) {
        const void* identifier = g_dxr.state_properties->GetShaderIdentifier(exports[i]);
        if (!identifier) {
            g_dxr.shader_table->Unmap(0, nullptr);
            return false;
        }
        std::memcpy(static_cast<uint8_t*>(mapped) + i * table_stride,
                    identifier, static_cast<size_t>(record_size));
    }
    g_dxr.shader_table->Unmap(0, nullptr);
    return true;
}

bool wait_for_gpu() {
    ++g_dxr.fence_value;
    if (FAILED(g_dxr.queue->Signal(g_dxr.fence.Get(), g_dxr.fence_value))) return false;
    if (g_dxr.fence->GetCompletedValue() < g_dxr.fence_value) {
        if (FAILED(g_dxr.fence->SetEventOnCompletion(
                g_dxr.fence_value, g_dxr.fence_event))) return false;
        return WaitForSingleObject(g_dxr.fence_event, INFINITE) == WAIT_OBJECT_0;
    }
    return true;
}

bool build_and_dispatch(NightPBRVertex* vertices, size_t count,
                        NightVec3 light_direction) {
    if (!count || count > UINT_MAX || count > UINT64_MAX / sizeof(NightPBRVertex) ||
        count > UINT64_MAX / sizeof(uint32_t)) return false;
    const UINT64 vertex_bytes = count * sizeof(NightPBRVertex);
    const UINT64 visibility_bytes = count * sizeof(uint32_t);
    ComPtr<ID3D12Resource> vertex_buffer;
    ComPtr<ID3D12Resource> blas;
    ComPtr<ID3D12Resource> blas_scratch;
    ComPtr<ID3D12Resource> tlas;
    ComPtr<ID3D12Resource> tlas_scratch;
    ComPtr<ID3D12Resource> instances;
    ComPtr<ID3D12Resource> visibility;
    ComPtr<ID3D12Resource> readback;
    if (!create_buffer(vertex_bytes, D3D12_HEAP_TYPE_UPLOAD,
            D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ,
            vertex_buffer) ||
        !create_buffer(visibility_bytes, D3D12_HEAP_TYPE_DEFAULT,
            D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
            D3D12_RESOURCE_STATE_UNORDERED_ACCESS, visibility) ||
        !create_buffer(visibility_bytes, D3D12_HEAP_TYPE_READBACK,
            D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, readback)) {
        return false;
    }
    void* mapped_vertices = nullptr;
    D3D12_RANGE no_read = {0, 0};
    if (FAILED(vertex_buffer->Map(0, &no_read, &mapped_vertices))) return false;
    std::memcpy(mapped_vertices, vertices, static_cast<size_t>(vertex_bytes));
    vertex_buffer->Unmap(0, nullptr);

    D3D12_RAYTRACING_GEOMETRY_DESC geometry = {};
    geometry.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
    geometry.Flags = D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
    geometry.Triangles.VertexBuffer.StartAddress = vertex_buffer->GetGPUVirtualAddress();
    geometry.Triangles.VertexBuffer.StrideInBytes = sizeof(NightPBRVertex);
    geometry.Triangles.VertexCount = static_cast<UINT>(count);
    geometry.Triangles.VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT;
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS blas_inputs = {};
    blas_inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
    blas_inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    blas_inputs.NumDescs = 1;
    blas_inputs.pGeometryDescs = &geometry;
    blas_inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO blas_info = {};
    g_dxr.device->GetRaytracingAccelerationStructurePrebuildInfo(&blas_inputs, &blas_info);
    if (!blas_info.ResultDataMaxSizeInBytes || !blas_info.ScratchDataSizeInBytes ||
        !create_buffer(blas_info.ResultDataMaxSizeInBytes, D3D12_HEAP_TYPE_DEFAULT,
            D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
            D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE, blas) ||
        !create_buffer(blas_info.ScratchDataSizeInBytes, D3D12_HEAP_TYPE_DEFAULT,
            D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
            D3D12_RESOURCE_STATE_UNORDERED_ACCESS, blas_scratch)) return false;

    D3D12_RAYTRACING_INSTANCE_DESC instance = {};
    instance.Transform[0][0] = 1.0f;
    instance.Transform[1][1] = 1.0f;
    instance.Transform[2][2] = 1.0f;
    instance.InstanceMask = 0xff;
    instance.AccelerationStructure = blas->GetGPUVirtualAddress();
    if (!create_buffer(sizeof(instance), D3D12_HEAP_TYPE_UPLOAD,
            D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ,
            instances)) return false;
    void* mapped_instance = nullptr;
    if (FAILED(instances->Map(0, &no_read, &mapped_instance))) return false;
    std::memcpy(mapped_instance, &instance, sizeof(instance));
    instances->Unmap(0, nullptr);

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS tlas_inputs = {};
    tlas_inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
    tlas_inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    tlas_inputs.NumDescs = 1;
    tlas_inputs.InstanceDescs = instances->GetGPUVirtualAddress();
    tlas_inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO tlas_info = {};
    g_dxr.device->GetRaytracingAccelerationStructurePrebuildInfo(&tlas_inputs, &tlas_info);
    if (!tlas_info.ResultDataMaxSizeInBytes || !tlas_info.ScratchDataSizeInBytes ||
        !create_buffer(tlas_info.ResultDataMaxSizeInBytes, D3D12_HEAP_TYPE_DEFAULT,
            D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
            D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE, tlas) ||
        !create_buffer(tlas_info.ScratchDataSizeInBytes, D3D12_HEAP_TYPE_DEFAULT,
            D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
            D3D12_RESOURCE_STATE_UNORDERED_ACCESS, tlas_scratch)) return false;

    if (FAILED(g_dxr.allocator->Reset()) ||
        FAILED(g_dxr.command_list->Reset(g_dxr.allocator.Get(), nullptr))) return false;
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build_blas = {};
    build_blas.Inputs = blas_inputs;
    build_blas.DestAccelerationStructureData = blas->GetGPUVirtualAddress();
    build_blas.ScratchAccelerationStructureData = blas_scratch->GetGPUVirtualAddress();
    g_dxr.command_list->BuildRaytracingAccelerationStructure(&build_blas, 0, nullptr);
    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    barrier.UAV.pResource = blas.Get();
    g_dxr.command_list->ResourceBarrier(1, &barrier);
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build_tlas = {};
    build_tlas.Inputs = tlas_inputs;
    build_tlas.DestAccelerationStructureData = tlas->GetGPUVirtualAddress();
    build_tlas.ScratchAccelerationStructureData = tlas_scratch->GetGPUVirtualAddress();
    g_dxr.command_list->BuildRaytracingAccelerationStructure(&build_tlas, 0, nullptr);
    barrier.UAV.pResource = tlas.Get();
    g_dxr.command_list->ResourceBarrier(1, &barrier);

    g_dxr.command_list->SetPipelineState1(g_dxr.state_object.Get());
    g_dxr.command_list->SetComputeRootSignature(g_dxr.root_signature.Get());
    g_dxr.command_list->SetComputeRootShaderResourceView(
        0, vertex_buffer->GetGPUVirtualAddress());
    g_dxr.command_list->SetComputeRootShaderResourceView(
        1, tlas->GetGPUVirtualAddress());
    g_dxr.command_list->SetComputeRootUnorderedAccessView(
        2, visibility->GetGPUVirtualAddress());
    uint32_t constants[5] = {
        static_cast<uint32_t>(count),
        static_cast<uint32_t>(sizeof(NightPBRVertex)), 0, 0, 0
    };
    const float direction[3] = {
        -light_direction.x, -light_direction.y, -light_direction.z
    };
    std::memcpy(&constants[2], &direction[0], sizeof(float));
    std::memcpy(&constants[3], &direction[1], sizeof(float));
    std::memcpy(&constants[4], &direction[2], sizeof(float));
    g_dxr.command_list->SetComputeRoot32BitConstants(3, 5, constants, 0);

    D3D12_DISPATCH_RAYS_DESC dispatch = {};
    const UINT64 table_stride = D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT;
    const UINT64 table_address = g_dxr.shader_table->GetGPUVirtualAddress();
    dispatch.RayGenerationShaderRecord = {table_address, table_stride};
    dispatch.MissShaderTable = {table_address + table_stride, table_stride, table_stride};
    dispatch.HitGroupTable = {table_address + table_stride * 2, table_stride, table_stride};
    dispatch.Width = static_cast<UINT>(count);
    dispatch.Height = 1;
    dispatch.Depth = 1;
    g_dxr.command_list->DispatchRays(&dispatch);

    D3D12_RESOURCE_BARRIER transitions[2] = {};
    transitions[0].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    transitions[0].Transition.pResource = visibility.Get();
    transitions[0].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    transitions[0].Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    transitions[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    transitions[1] = transitions[0];
    transitions[1].Transition.pResource = visibility.Get();
    g_dxr.command_list->ResourceBarrier(1, transitions);
    g_dxr.command_list->CopyResource(readback.Get(), visibility.Get());
    transitions[0].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
    transitions[0].Transition.StateAfter = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    g_dxr.command_list->ResourceBarrier(1, transitions);
    if (FAILED(g_dxr.command_list->Close())) return false;
    ID3D12CommandList* lists[] = {g_dxr.command_list.Get()};
    g_dxr.queue->ExecuteCommandLists(1, lists);
    if (!wait_for_gpu()) return false;

    void* mapped_output = nullptr;
    D3D12_RANGE read_range = {0, static_cast<SIZE_T>(visibility_bytes)};
    if (FAILED(readback->Map(0, &read_range, &mapped_output))) return false;
    const uint32_t* values = static_cast<const uint32_t*>(mapped_output);
    for (size_t i = 0; i < count; ++i) {
        vertices[i].ray_visibility = values[i] ? 1.0f : 0.0f;
    }
    D3D12_RANGE no_write = {0, 0};
    readback->Unmap(0, &no_write);
    return true;
}

} // namespace

bool night_dxr_shadows_initialize(void) {
    if (g_dxr.ready) return true;
    ComPtr<IDXGIFactory4> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;
    for (UINT index = 0; ; ++index) {
        ComPtr<IDXGIAdapter1> adapter;
        if (factory->EnumAdapters1(index, &adapter) == DXGI_ERROR_NOT_FOUND) break;
        DXGI_ADAPTER_DESC1 desc;
        if (FAILED(adapter->GetDesc1(&desc)) || (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
            continue;
        }
        ComPtr<ID3D12Device> base_device;
        if (FAILED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0,
                                     IID_PPV_ARGS(&base_device))) ||
            FAILED(base_device.As(&g_dxr.device))) continue;
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 options = {};
        if (FAILED(g_dxr.device->CheckFeatureSupport(
                D3D12_FEATURE_D3D12_OPTIONS5, &options, sizeof(options))) ||
            options.RaytracingTier < D3D12_RAYTRACING_TIER_1_0) {
            g_dxr.device.Reset();
            continue;
        }
        D3D12_COMMAND_QUEUE_DESC queue_desc = {};
        queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        if (FAILED(g_dxr.device->CreateCommandQueue(
                &queue_desc, IID_PPV_ARGS(&g_dxr.queue))) ||
            FAILED(g_dxr.device->CreateCommandAllocator(
                D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_dxr.allocator))) ||
            FAILED(g_dxr.device->CreateCommandList(
                0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_dxr.allocator.Get(), nullptr,
                IID_PPV_ARGS(&g_dxr.command_list))) ||
            FAILED(g_dxr.command_list->Close()) ||
            FAILED(g_dxr.device->CreateFence(
                0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_dxr.fence)))) {
            night_dxr_shadows_shutdown();
            return false;
        }
        g_dxr.fence_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!g_dxr.fence_event || !create_pipeline()) {
            night_dxr_shadows_shutdown();
            return false;
        }
        g_dxr.ready = true;
        return true;
    }
    return false;
}

void night_dxr_shadows_shutdown(void) {
    if (g_dxr.queue && g_dxr.fence && g_dxr.fence_event) wait_for_gpu();
    if (g_dxr.fence_event) CloseHandle(g_dxr.fence_event);
    g_dxr = {};
}

bool night_dxr_shadows_supported(void) {
    return g_dxr.ready;
}

bool night_dxr_shadows_execute(NightPBRVertex* vertices, size_t vertex_count,
                               NightVec3 light_direction) {
    if (!g_dxr.ready || !vertices || vertex_count < 3 ||
        vertex_count % 3 != 0) return false;
    if (!build_and_dispatch(vertices, vertex_count, light_direction)) {
        std::fprintf(stderr, "[NightFramework] DXR shadow dispatch failed; using shadow maps.\n");
        return false;
    }
    return true;
}

#endif
