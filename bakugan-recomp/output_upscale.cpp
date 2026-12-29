#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <iterator>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>
#include "rsx_d3d12_backend.h"
#include "output_upscale.h"
#include "arena_effects.h"

extern "C" unsigned cellGcm_flip_request_count();

using Microsoft::WRL::ComPtr;
namespace {
constexpr u32 OUTPUT_FRAMES = 3;
constexpr u32 SMAA_EDGES_DESCRIPTOR = OUTPUT_FRAMES;
constexpr u32 SMAA_WEIGHTS_DESCRIPTOR = SMAA_EDGES_DESCRIPTOR + 1;
constexpr u32 HUDLESS_DESCRIPTOR_BASE = SMAA_WEIGHTS_DESCRIPTOR + 1;
constexpr u32 SCENE_AA_DESCRIPTOR_BASE = HUDLESS_DESCRIPTOR_BASE + OUTPUT_FRAMES;

struct output_state {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> smaa_edge, smaa_weight, smaa_blend, copy;
    ComPtr<ID3D12PipelineState> arena;
    u32 arena_id{}, arena_start{}, last_flip{};
    ComPtr<ID3D12DescriptorHeap> srv_heap, rtv_heap;
    ComPtr<ID3D12Resource> smaa_edges, smaa_weights;
    ID3D12Resource* inputs[OUTPUT_FRAMES * 3]{};
    ID3D12Resource* outputs[OUTPUT_FRAMES * 3]{};
    UINT srv_step{}, rtv_step{}, constants[16]{};
    rsx_d3d12_output_rect content{};
    UINT width{}, height{}, input_width{}, input_height{};
    bool aa_enabled = true;
    D3D12_RESOURCE_STATES smaa_edges_state = D3D12_RESOURCE_STATE_COMMON;
    D3D12_RESOURCE_STATES smaa_weights_state = D3D12_RESOURCE_STATE_COMMON;
};
output_state output;

bool failed(HRESULT hr, const char* operation) {
    if (SUCCEEDED(hr)) return false;
    std::fprintf(stderr, "[OUTPUT] %s failed: %08lX\n", operation, static_cast<unsigned long>(hr));
    return true;
}
D3D12_CPU_DESCRIPTOR_HANDLE cpu_handle(ID3D12DescriptorHeap* heap, UINT step, UINT index) {
    auto handle = heap->GetCPUDescriptorHandleForHeapStart();
    handle.ptr += SIZE_T(step) * index;
    return handle;
}
D3D12_GPU_DESCRIPTOR_HANDLE gpu_handle(UINT index) {
    auto handle = output.srv_heap->GetGPUDescriptorHandleForHeapStart();
    handle.ptr += UINT64(output.srv_step) * index;
    return handle;
}
void transition(ID3D12GraphicsCommandList* list, ID3D12Resource* resource,
                D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = resource;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = before;
    barrier.Transition.StateAfter = after;
    list->ResourceBarrier(1, &barrier);
}
uint64_t fnv1a64(uint64_t hash, const void* data, size_t size) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ull;
    }
    return hash;
}
std::wstring present_cache_path(const std::wstring& hlsl_path, const char* entry, const char* target) {
    wchar_t dir[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"PS3_SHADERCACHE", dir, MAX_PATH);
    if (!n || n >= MAX_PATH) {
        wchar_t local[MAX_PATH] = {};
        n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        if (!n || n >= MAX_PATH) return {};
        swprintf_s(dir, L"%ls\\BakuganRecomp\\shadercache", local);
    }
    CreateDirectoryW(dir, nullptr);
    std::ifstream f(hlsl_path, std::ios::binary);
    if (!f) return {};
    std::vector<char> src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    uint64_t h = 14695981039346656037ull;
    h = fnv1a64(h, src.data(), src.size());
    h = fnv1a64(h, entry, std::strlen(entry) + 1);
    h = fnv1a64(h, target, std::strlen(target) + 1);
    wchar_t out[MAX_PATH] = {};
    swprintf_s(out, L"%ls\\present_v1_%016llX.dxbc", dir, static_cast<unsigned long long>(h));
    return out;
}
bool compile(const std::wstring& path, const char* entry, const char* target, ComPtr<ID3DBlob>& blob) {
    ComPtr<ID3DBlob> errors;
    static int cold_audit = -1;
    if (cold_audit < 0) {
        const char* e = std::getenv("RSX_COLD_AUDIT");
        cold_audit = e && std::atoi(e) != 0;
    }
    LARGE_INTEGER freq{}, t0{}, t1{};
    if (cold_audit) {
        QueryPerformanceFrequency(&freq);
        QueryPerformanceCounter(&t0);
    }
    const std::wstring cache_file = present_cache_path(path, entry, target);
    if (!cache_file.empty()) {
        std::ifstream in(cache_file, std::ios::binary | std::ios::ate);
        if (in) {
            const auto sz = in.tellg();
            if (sz >= 4 && sz <= (1 << 20)) {
                in.seekg(0);
                std::vector<char> buf(static_cast<size_t>(sz));
                if (in.read(buf.data(), sz) && std::memcmp(buf.data(), "DXBC", 4) == 0 &&
                    SUCCEEDED(D3DCreateBlob(buf.size(), &blob)) && blob) {
                    std::memcpy(blob->GetBufferPointer(), buf.data(), buf.size());
                    if (cold_audit && freq.QuadPart) {
                        QueryPerformanceCounter(&t1);
                        const double ms = double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(freq.QuadPart);
                        std::fprintf(stderr, "[COLD_AUDIT output_upscale] entry=%s target=%s cache=HIT blob=%p out=%zuB ms=%.3f\n",
                                     entry, target, static_cast<void*>(blob.Get()), buf.size(), ms);
                    }
                    return true;
                }
            }
        }
    }
    HRESULT hr = D3DCompileFromFile(path.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
        entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3 | D3DCOMPILE_ENABLE_STRICTNESS, 0, &blob, &errors);
    if (SUCCEEDED(hr) && blob && !cache_file.empty()) {
        const std::wstring tmp = cache_file + L".tmp";
        std::ofstream out(tmp, std::ios::binary);
        if (out) {
            out.write(static_cast<const char*>(blob->GetBufferPointer()),
                      static_cast<std::streamsize>(blob->GetBufferSize()));
            out.close();
            if (!MoveFileExW(tmp.c_str(), cache_file.c_str(), MOVEFILE_REPLACE_EXISTING))
                DeleteFileW(tmp.c_str());
        }
    }
    if (cold_audit && freq.QuadPart) {
        QueryPerformanceCounter(&t1);
        const double ms = double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(freq.QuadPart);
        std::fprintf(stderr, "[COLD_AUDIT output_upscale] entry=%s target=%s cache=MISS blob=%p out=%zuB ms=%.3f hr=0x%08lX\n",
                     entry, target, static_cast<void*>(blob.Get()),
                     blob ? size_t(blob->GetBufferSize()) : 0u, ms, hr);
    }
    if (FAILED(hr) && errors)
        std::fprintf(stderr, "[OUTPUT] %s: %.*s\n", entry, int(errors->GetBufferSize()),
                     static_cast<const char*>(errors->GetBufferPointer()));
    return !failed(hr, entry);
}
bool create_rt_2d(UINT w, UINT h, DXGI_FORMAT fmt, UINT heap_index, ComPtr<ID3D12Resource>& out,
                  const char* tag) {
    D3D12_HEAP_PROPERTIES properties{};
    properties.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC texture{};
    texture.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    texture.Width = w;
    texture.Height = h;
    texture.DepthOrArraySize = 1;
    texture.MipLevels = 1;
    texture.Format = fmt;
    texture.SampleDesc.Count = 1;
    texture.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    if (failed(output.device->CreateCommittedResource(&properties, D3D12_HEAP_FLAG_NONE,
            &texture, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&out)), tag))
        return false;
    output.device->CreateRenderTargetView(out.Get(), nullptr,
        cpu_handle(output.rtv_heap.Get(), output.rtv_step, heap_index));
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = fmt;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    output.device->CreateShaderResourceView(out.Get(), &srv,
        cpu_handle(output.srv_heap.Get(), output.srv_step, heap_index));
    return true;
}

int resize(void*, u32 width, u32 height);

int initialize(void*, void* device, void*, u32 input_width, u32 input_height,
               u32 output_width, u32 output_height) {
    output.device = static_cast<ID3D12Device*>(device);
    output.input_width = input_width;
    output.input_height = input_height;
    D3D12_DESCRIPTOR_RANGE range0{};
    range0.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range0.NumDescriptors = 1;
    range0.BaseShaderRegister = 0;
    D3D12_DESCRIPTOR_RANGE range1{};
    range1.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range1.NumDescriptors = 1;
    range1.BaseShaderRegister = 1;
    D3D12_ROOT_PARAMETER parameters[3]{};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[0].DescriptorTable.NumDescriptorRanges = 1;
    parameters[0].DescriptorTable.pDescriptorRanges = &range0;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[1].DescriptorTable.NumDescriptorRanges = 1;
    parameters[1].DescriptorTable.pDescriptorRanges = &range1;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[2].Constants.Num32BitValues = std::size(output.constants);
    parameters[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC samplers[2]{};
    for (int s = 0; s < 2; ++s) {
        samplers[s].Filter = s == 0 ? D3D12_FILTER_MIN_MAG_MIP_LINEAR : D3D12_FILTER_MIN_MAG_MIP_POINT;
        samplers[s].AddressU = samplers[s].AddressV = samplers[s].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        samplers[s].MaxLOD = D3D12_FLOAT32_MAX;
        samplers[s].ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        samplers[s].ShaderRegister = (UINT)s;
        samplers[s].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    }
    D3D12_ROOT_SIGNATURE_DESC desc{};
    desc.NumParameters = 3; desc.pParameters = parameters;
    desc.NumStaticSamplers = 2; desc.pStaticSamplers = samplers;
    ComPtr<ID3DBlob> serialized, errors;
    if (failed(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1,
                                          &serialized, &errors), "root serialization")) return -1;
    if (failed(output.device->CreateRootSignature(0, serialized->GetBufferPointer(),
            serialized->GetBufferSize(), IID_PPV_ARGS(&output.root)), "root signature")) return -1;
    wchar_t executable[32768];
    DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
    if (!length || length >= 32768) return -1;
    std::wstring path(executable, length);
    auto slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return -1;
    path.resize(slash + 1); path += L"shaders\\present.hlsl";
    ComPtr<ID3DBlob> vs, edge_ps, weight_ps, blend_ps, copy, effects;
    bool ok_vs = false, ok_edge = true, ok_weight = true, ok_blend = true, ok_copy = false, ok_arena = false;
    const bool need_aa = output.aa_enabled;
    const bool need_arena = bakugan::arena::enabled();
    std::vector<std::thread> jobs;
    jobs.emplace_back([&]() { ok_vs = compile(path, "vs_main", "vs_5_0", vs); });
    jobs.emplace_back([&]() { ok_copy = compile(path, "copy_main", "ps_5_0", copy); });
    if (need_aa) {
        jobs.emplace_back([&]() { ok_edge = compile(path, "smaa_edge_main", "ps_5_0", edge_ps); });
        jobs.emplace_back([&]() { ok_weight = compile(path, "smaa_weight_main", "ps_5_0", weight_ps); });
        jobs.emplace_back([&]() { ok_blend = compile(path, "smaa_scene_blend_main", "ps_5_0", blend_ps); });
    }
    if (need_arena) {
        const char* arena_entry = need_aa ? "arena_smaa_main" : "arena_main";
        jobs.emplace_back([&, arena_entry]() { ok_arena = compile(path, arena_entry, "ps_5_0", effects); });
    }
    for (auto& t : jobs) t.join();
    if (!ok_vs || !ok_copy || (need_aa && (!ok_edge || !ok_weight || !ok_blend))) return -1;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pipeline{};
    pipeline.pRootSignature = output.root.Get();
    pipeline.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pipeline.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pipeline.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pipeline.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pipeline.RasterizerState.DepthClipEnable = TRUE;
    pipeline.SampleMask = UINT_MAX;
    pipeline.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pipeline.NumRenderTargets = 1;
    pipeline.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    pipeline.SampleDesc.Count = 1;
    if (need_aa) {
        pipeline.RTVFormats[0] = DXGI_FORMAT_R8G8_UNORM;
        pipeline.PS = {edge_ps->GetBufferPointer(), edge_ps->GetBufferSize()};
        if (failed(output.device->CreateGraphicsPipelineState(&pipeline, IID_PPV_ARGS(&output.smaa_edge)), "SMAA edge"))
            return -1;
        pipeline.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        pipeline.PS = {weight_ps->GetBufferPointer(), weight_ps->GetBufferSize()};
        if (failed(output.device->CreateGraphicsPipelineState(&pipeline, IID_PPV_ARGS(&output.smaa_weight)), "SMAA weight"))
            return -1;
        pipeline.PS = {blend_ps->GetBufferPointer(), blend_ps->GetBufferSize()};
        if (failed(output.device->CreateGraphicsPipelineState(&pipeline, IID_PPV_ARGS(&output.smaa_blend)), "SMAA blend"))
            return -1;
    }
    {
        pipeline.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        pipeline.PS = {copy->GetBufferPointer(), copy->GetBufferSize()};
        if (failed(output.device->CreateGraphicsPipelineState(&pipeline, IID_PPV_ARGS(&output.copy)), "copy pipeline"))
            return -1;
    }
    if (need_arena && ok_arena && effects) {
        pipeline.PS = {effects->GetBufferPointer(), effects->GetBufferSize()};
        failed(output.device->CreateGraphicsPipelineState(&pipeline, IID_PPV_ARGS(&output.arena)),
               "arena effects");
    }
    D3D12_DESCRIPTOR_HEAP_DESC heap{};
    heap.NumDescriptors = SCENE_AA_DESCRIPTOR_BASE + OUTPUT_FRAMES;
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (failed(output.device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&output.srv_heap)), "SRV heap")) return -1;
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    if (failed(output.device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&output.rtv_heap)), "RTV heap")) return -1;
    output.srv_step = output.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    output.rtv_step = output.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    if (output.aa_enabled &&
        (!create_rt_2d(input_width, input_height, DXGI_FORMAT_R8G8_UNORM, SMAA_EDGES_DESCRIPTOR,
                       output.smaa_edges, "SMAA edges") ||
         !create_rt_2d(input_width, input_height, DXGI_FORMAT_R8G8B8A8_UNORM, SMAA_WEIGHTS_DESCRIPTOR,
                       output.smaa_weights, "SMAA weights")))
        return -1;
    return resize(nullptr, output_width, output_height);
}

void set_viewport(ID3D12GraphicsCommandList* list, const rsx_d3d12_output_rect& rect) {
    const D3D12_VIEWPORT viewport{float(rect.x), float(rect.y), float(rect.width), float(rect.height), 0, 1};
    const D3D12_RECT scissor{LONG(rect.x), LONG(rect.y), LONG(rect.x + rect.width), LONG(rect.y + rect.height)};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
}

int record_output(void* command_list, void* input, void* destination, u32 frame, bool hudless) {
    if (frame >= OUTPUT_FRAMES) return -1;
    const u32 descriptor = hudless ? HUDLESS_DESCRIPTOR_BASE + frame : frame;
    const u32 cache_slot = hudless ? OUTPUT_FRAMES + frame : frame;
    auto* list = static_cast<ID3D12GraphicsCommandList*>(command_list);
    auto* source = static_cast<ID3D12Resource*>(input);
    auto* target = static_cast<ID3D12Resource*>(destination);
    if (output.inputs[cache_slot] != source) {
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.Texture2D.MipLevels = 1;
        output.device->CreateShaderResourceView(source, &srv,
            cpu_handle(output.srv_heap.Get(), output.srv_step, descriptor));
        output.inputs[cache_slot] = source;
    }
    if (output.outputs[cache_slot] != target) {
        output.device->CreateRenderTargetView(target, nullptr,
            cpu_handle(output.rtv_heap.Get(), output.rtv_step, descriptor));
        output.outputs[cache_slot] = target;
    }
    transition(list, source, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    ID3D12DescriptorHeap* heaps[] = {output.srv_heap.Get()};
    list->SetDescriptorHeaps(1, heaps);
    list->SetGraphicsRootSignature(output.root.Get());
    list->SetGraphicsRoot32BitConstants(2, std::size(output.constants), output.constants, 0);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    set_viewport(list, output.content);
    transition(list, target, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_RENDER_TARGET);
    const auto rtv = cpu_handle(output.rtv_heap.Get(), output.rtv_step, descriptor);
    if (output.content.width != output.width || output.content.height != output.height) {
        constexpr float black[] = {0, 0, 0, 1};
        list->ClearRenderTargetView(rtv, black, 0, nullptr);
    }
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);

    list->SetPipelineState(output.copy.Get());
    list->SetGraphicsRootDescriptorTable(0, gpu_handle(descriptor));
    list->DrawInstanced(3, 1, 0, 0);
    transition(list, source, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COMMON);
    transition(list, target, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COMMON);
    return 0;
}
/* 3D-only SMAA: anti-aliases the pre-HUD battle scene before 2D UI/text draws. */
int record_scene_aa(void*, void* command_list, void* input, void* destination, u32 frame) {
    if (frame >= OUTPUT_FRAMES) return 0;
    const u32 flip = cellGcm_flip_request_count();
    const u32 arena = output.arena ? bakugan::arena::active_field(flip) : 0;
    if (arena != output.arena_id || flip - output.last_flip > 6) {
        output.arena_start = flip;
        output.arena_id = arena;
        if (arena) std::fprintf(stderr, "[arena] scene effect=%02u flip=%u\n", arena, flip);
    }
    output.last_flip = flip;
    bakugan::arena::ventus_frame.store(arena == bakugan::arena::VENTUS ?
        flip - output.arena_start + 1u : 0u, std::memory_order_relaxed);
    if (!output.aa_enabled && !arena) return 0;
    output.constants[13] = arena;
    output.constants[14] = flip - output.arena_start;
    const u32 descriptor = SCENE_AA_DESCRIPTOR_BASE + frame;
    const u32 cache_slot = OUTPUT_FRAMES * 2 + frame;
    auto* list = static_cast<ID3D12GraphicsCommandList*>(command_list);
    auto* source = static_cast<ID3D12Resource*>(input);
    auto* target = static_cast<ID3D12Resource*>(destination);
    if (output.inputs[cache_slot] != source) {
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.Texture2D.MipLevels = 1;
        output.device->CreateShaderResourceView(source, &srv,
            cpu_handle(output.srv_heap.Get(), output.srv_step, descriptor));
        output.inputs[cache_slot] = source;
    }
    if (output.outputs[cache_slot] != target) {
        output.device->CreateRenderTargetView(target, nullptr,
            cpu_handle(output.rtv_heap.Get(), output.rtv_step, descriptor));
        output.outputs[cache_slot] = target;
    }
    transition(list, source, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    ID3D12DescriptorHeap* heaps[] = {output.srv_heap.Get()};
    list->SetDescriptorHeaps(1, heaps);
    list->SetGraphicsRootSignature(output.root.Get());
    list->SetGraphicsRoot32BitConstants(2, std::size(output.constants), output.constants, 0);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    set_viewport(list, {0, 0, output.input_width, output.input_height});

    if (!output.aa_enabled) {
        const auto rtv = cpu_handle(output.rtv_heap.Get(), output.rtv_step, descriptor);
        list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        list->SetPipelineState(output.arena.Get());
        list->SetGraphicsRootDescriptorTable(0, gpu_handle(descriptor));
        list->DrawInstanced(3, 1, 0, 0);
        transition(list, source, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COMMON);
        return 0;
    }
    transition(list, output.smaa_edges.Get(), output.smaa_edges_state, D3D12_RESOURCE_STATE_RENDER_TARGET);
    auto rtv = cpu_handle(output.rtv_heap.Get(), output.rtv_step, SMAA_EDGES_DESCRIPTOR);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    list->SetPipelineState(output.smaa_edge.Get());
    list->SetGraphicsRootDescriptorTable(0, gpu_handle(descriptor));
    list->DrawInstanced(3, 1, 0, 0);
    transition(list, output.smaa_edges.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    output.smaa_edges_state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

    transition(list, output.smaa_weights.Get(), output.smaa_weights_state, D3D12_RESOURCE_STATE_RENDER_TARGET);
    rtv = cpu_handle(output.rtv_heap.Get(), output.rtv_step, SMAA_WEIGHTS_DESCRIPTOR);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    list->SetPipelineState(output.smaa_weight.Get());
    list->SetGraphicsRootDescriptorTable(0, gpu_handle(SMAA_EDGES_DESCRIPTOR));
    list->DrawInstanced(3, 1, 0, 0);
    transition(list, output.smaa_weights.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    output.smaa_weights_state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

    rtv = cpu_handle(output.rtv_heap.Get(), output.rtv_step, descriptor);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    list->SetPipelineState(arena ? output.arena.Get() : output.smaa_blend.Get());
    list->SetGraphicsRootDescriptorTable(0, gpu_handle(descriptor));
    list->SetGraphicsRootDescriptorTable(1, gpu_handle(SMAA_WEIGHTS_DESCRIPTOR));
    list->DrawInstanced(3, 1, 0, 0);
    transition(list, source, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COMMON);
    return 0;
}
int record(void*, void* commands, void* input, void* output, u32 frame) {
    return record_output(commands, input, output, frame, false);
}
int record_hudless(void*, void* commands, void* input, void* output, u32 frame) {
    return record_output(commands, input, output, frame, true);
}
int resize(void*, u32 width, u32 height) {
    const auto content = rsx_d3d12_fit_16_9(width, height);
    if (!content.width || !content.height) return -1;
    const bool size_changed = !output.content.width || output.width != width || output.height != height;
    for (auto& cached : output.outputs) cached = nullptr;
    output.width = width;
    output.height = height;
    output.content = content;
    output.constants[0] = content.width;
    output.constants[1] = content.height;
    output.constants[2] = output.input_width;
    output.constants[3] = output.input_height;
    output.constants[4] = content.x;
    output.constants[5] = content.y;
    if (size_changed)
        std::fprintf(stderr, "[OUTPUT] render=%ux%u client=%ux%u content=%ux%u+%u+%u\n",
                     output.input_width, output.input_height, width, height,
                     content.width, content.height, content.x, content.y);
    return 0;
}
void shutdown(void*) { output = output_state{}; }
}

int bakugan_output_configure(unsigned render_height) {
    const char* window_mode = std::getenv("PS3_WINDOW_MODE");
    if (window_mode && *window_mode && _stricmp(window_mode, "windowed") &&
        _stricmp(window_mode, "borderless") && _stricmp(window_mode, "fullscreen")) {
        std::fprintf(stderr, "[OUTPUT] PS3_WINDOW_MODE must be windowed, borderless or fullscreen\n");
        return -1;
    }

    unsigned window_height = render_height;
    // Diagnostic scripts may size the initial window independently.
    if (const char* setting = std::getenv("PS3_OUTPUT"); setting && *setting) {
        const int height = !_stricmp(setting, "4k") ? 2160 : std::atoi(setting);
        if (height >= 480 && height <= 4320)
            window_height = static_cast<unsigned>(height);
    }
    const auto window = rsx_d3d12_fit_16_9(window_height * 16 / 9, window_height);

    bool aa = true;
    const char* aa_env = std::getenv("PS3_AA");
    if (aa_env && *aa_env) {
        if (!_stricmp(aa_env, "off") || !std::strcmp(aa_env, "0"))
            aa = false;
        else if (!_stricmp(aa_env, "smaa") || !std::strcmp(aa_env, "1"))
            aa = true;
        else {
            std::fprintf(stderr, "[OUTPUT] PS3_AA must be smaa or off\n");
            return -1;
        }
    }
    output.aa_enabled = aa;
    const char* deband = std::getenv("PS3_DEBAND");
    const float deband_on = (deband && std::strcmp(deband, "0") == 0) ? 0.0f : 1.0f;
    std::memcpy(&output.constants[12], &deband_on, sizeof deband_on);

    float grade_sat = 1.0f, grade_con = 1.0f, grade_gam = 1.0f, grade_on = 0.0f;
    const char* grade_name = "off";
    if (const char* g = std::getenv("PS3_GRADE"); g && *g) {
        if (!_stricmp(g, "vivid"))      { grade_sat = 1.18f; grade_con = 1.06f; grade_on = 1.0f; grade_name = "vivid"; }
        else if (!_stricmp(g, "anime")) { grade_sat = 1.32f; grade_con = 1.14f; grade_gam = 0.94f; grade_on = 1.0f; grade_name = "anime"; }
        else if (_stricmp(g, "off")) {
            std::fprintf(stderr, "[OUTPUT] PS3_GRADE must be off, vivid or anime\n");
            return -1;
        }
    }
    std::fprintf(stderr, "[OUTPUT] aa=%s (3D scene only) grade=%s (sat=%.2f con=%.2f gam=%.2f)\n",
                 output.aa_enabled ? "smaa" : "off", grade_name, grade_sat, grade_con, grade_gam);
    std::memcpy(&output.constants[8], &grade_sat, sizeof grade_sat);
    std::memcpy(&output.constants[9], &grade_con, sizeof grade_con);
    std::memcpy(&output.constants[10], &grade_gam, sizeof grade_gam);
    std::memcpy(&output.constants[11], &grade_on, sizeof grade_on);
    const rsx_d3d12_output_pass pass{
        window.width, window.height, nullptr, initialize, record, shutdown, record_hudless, resize,
        output.aa_enabled || bakugan::arena::enabled() ? record_scene_aa : nullptr
    };
    return rsx_d3d12_backend_set_output_pass(&pass);
}

bool bakugan_output_smaa_active() { return output.device && output.aa_enabled; }
