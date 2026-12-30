#include "load_profile.h"
// Render the same modular draw path into a readback surface without starting the guest.
#include "femc_player.h"
#include "editor_icons.h"
#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <fstream>
#include <cmath>
#include <stdexcept>

using namespace bakugan::native_char;
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

static void require(HRESULT hr) {
    if (FAILED(hr)) throw hr;
}

int main(int argc, char **argv) try {
    if (argc < 3 || std::string(argv[1]) != "--manifest") return 2;
    const fs::path out = argc > 3 ? argv[3] : "character_frames";
    fs::create_directories(out);
    constexpr UINT side = 768;
    const bool bench = argc > 4 && std::string(argv[4]) == "--bench";
    LoadProfile::enabled = bench;
    LoadProfile total;
    FemcPlayer model;
    LoadProfile kickoff;
    model.preload(argv[2], argc > 5 && std::string(argv[5]) == "--native-femc");
    kickoff.mark("preload_launch");
    ComPtr<ID3D12Device> dev;
    require(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev)));
    ComPtr<ID3D12CommandQueue> queue;
    D3D12_COMMAND_QUEUE_DESC q{};
    require(dev->CreateCommandQueue(&q, IID_PPV_ARGS(&queue)));
    LoadProfile startup;
    model.start_gpu(dev.Get(), queue.Get());
    startup.mark("gpu_launch");
    // Check the game's nonblocking query before waiting for the offline capture.
    LoadProfile query;
    const bool resident = model.poll_ready();
    query.mark("poll");
    if (!resident && !model.poll_ready(true)) throw std::runtime_error("modular load failed");
    startup.mark("init");
    if (bench) {
        std::fprintf(stderr, "TIME ready %.4f\n", total.elapsed());
        auto blank = [](uint8_t *, const uint8_t *, uint32_t, const void *) {};
        if (!model.icons(0xe91932e2ef2c0ab4ULL,1024,nullptr,nullptr,blank)) return 3;
        startup.mark("clothes");
        if (!model.icons(0x91b358dc55e22648ULL,512,nullptr,nullptr,blank)) return 3;
        startup.mark("head");
    }
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    require(dev->CreateCommandAllocator(q.Type, IID_PPV_ARGS(&alloc)));
    require(dev->CreateCommandList(0, q.Type, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd)));
    require(cmd->Close());
    ComPtr<ID3D12Fence> fence;
    require(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
    UINT64 serial = 0;
    ComPtr<ID3D12DescriptorHeap> heaps[2];
    ComPtr<ID3D12Resource> tex[2], readback;
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = desc.Height = side;
    desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    for (int i = 0; i < 2; ++i) {
        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = i ? D3D12_DESCRIPTOR_HEAP_TYPE_DSV : D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        hd.NumDescriptors = 1;
        require(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heaps[i])));
        desc.Format = i ? DXGI_FORMAT_D24_UNORM_S8_UINT : DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.Flags = i ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        require(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &desc,
            i ? D3D12_RESOURCE_STATE_DEPTH_WRITE : D3D12_RESOURCE_STATE_RENDER_TARGET,
            nullptr, IID_PPV_ARGS(&tex[i])));
    }
    auto rt = heaps[0]->GetCPUDescriptorHandleForHeapStart();
    auto ds = heaps[1]->GetCPUDescriptorHandleForHeapStart();
    dev->CreateRenderTargetView(tex[0].Get(), nullptr, rt);
    dev->CreateDepthStencilView(tex[1].Get(), nullptr, ds);
    D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.pResource = tex[0].Get();
    desc = tex[0]->GetDesc();
    UINT64 bytes;
    dev->GetCopyableFootprints(&desc, 0, 1, 0, &dst.PlacedFootprint, nullptr, nullptr, &bytes);
    hp.Type = D3D12_HEAP_TYPE_READBACK;
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bytes;
    desc.Height = 1;
    desc.Format = DXGI_FORMAT_UNKNOWN;
    desc.Flags = D3D12_RESOURCE_FLAG_NONE;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    require(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&readback)));
    dst.pResource = readback.Get();
    McSelectors sel{};
    using Icon = CharRenderParams::Icon;
    int key = 0;
    uint32_t ventus_frame = 0;
    uint32_t expr_eye = 0, expr_brow = 0, expr_mouth = 0;
    auto render = [&](std::string name, float center, float span, float angle, Icon icon = Icon::None, float cam_x = 0.0f) {
        require(alloc->Reset());
        require(cmd->Reset(alloc.Get(), nullptr));
        D3D12_VIEWPORT vp{0,0,side,side,0,1};
        D3D12_RECT rect{0,0,side,side};
        cmd->RSSetViewports(1,&vp);
        cmd->RSSetScissorRects(1,&rect);
        cmd->OMSetRenderTargets(1,&rt,FALSE,&ds);
        const float clear[4]{};
        cmd->ClearRenderTargetView(rt,clear,0,nullptr);
        cmd->ClearDepthStencilView(ds,D3D12_CLEAR_FLAG_DEPTH,1,0,0,nullptr);
        CharRenderParams p{};
        p.icon = icon;
        p.ventus_frame = ventus_frame;
        p.eye_shape_cell = expr_eye;
        p.brow_cell = expr_brow;
        p.mouth_cell = expr_mouth;
        if (key) {
            const float world[16] = {0.1f,0,0,0, 0,0.1f,0,0, 0,0,0.1f,0, 0,0,0,1};
            const float sun[] = {0.85f * key, 0.4f, 0.34f};
            const float ambient[] = {0.94f,0.98f,1.04f}, diffuse[] = {1.02f,1.0f,0.99f};
            if (!apply_scene_light(p, world, sun, ambient, diffuse) || p.light_dir[0]*key < 0.8f)
                throw std::runtime_error("scene light binding failed");
        }
        p.model_scale = 1;
        for (float &s : p.vp_posscale) s = 1;
        const float c = std::cos(angle), s = std::sin(angle);
        p.mvp[0] = 2*c/span;
        p.mvp[2] = 2*s/span;
        p.mvp[3] = (-6*s - 2*cam_x*c)/span;
        p.mvp[5] = 2/span;
        p.mvp[7] = -2*center/span;
        p.mvp[8] = s/160;
        p.mvp[10] = -c/160;
        p.mvp[11] = 0.5f;
        p.mvp[15] = 1;
        LoadProfile draw;
        if (!model.draw(cmd.Get(),p,sel,nullptr,nullptr,ventus_frame,ventus_frame ? 3u : 0u))
            throw std::runtime_error("character draw failed");
        draw.mark(name.c_str());
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Transition.pResource = tex[0].Get();
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        cmd->ResourceBarrier(1,&barrier);
        cmd->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);
        cmd->ResourceBarrier(1,&barrier);
        require(cmd->Close());
        ID3D12CommandList *lists[]{cmd.Get()};
        queue->ExecuteCommandLists(1, lists);
        require(queue->Signal(fence.Get(),++serial));
        require(fence->SetEventOnCompletion(serial,nullptr));
        void *pixels;
        require(readback->Map(0,nullptr,&pixels));
        std::ofstream file(out / (name + ".rgba"),std::ios::binary);
        file.write(static_cast<char *>(pixels),bytes);
        readback->Unmap(0,nullptr);
        if (!file) throw std::runtime_error("readback write failed");
    };
    if (bench) {
        render("first",120,67,0);
        sel.hair_style = 1;
        render("hair",120,67,0);
        sel.top_style = 1;
        render("top",120,67,0);
        sel.hair_style = sel.top_style = 0;
        render("back",120,67,0);
        sel.hair_style = sel.top_style = 1;
        render("repeat",120,67,0);
        model.shutdown();
        return 0;
    }
    if (argc > 4 && std::string(argv[4]) == "--ventus") {
        for (int i = 0; i < 8; ++i) {
            sel.hair_style = i;
            sel.bottom_style = i % 6;
            sel.bottom_color = i % 6;
            for (uint32_t tick : {0u, 15u, 33u, 58u, 91u}) {
                ventus_frame = tick;
                render("wind" + std::to_string(i) + "_" + std::to_string(tick), 83, 152, 0);
            }
        }
        model.shutdown();
        return 0;
    }
    if (argc > 4 && std::string(argv[4]) == "--hand-qa") {
        sel = {};
        sel.hair_style = 2; sel.hair_color = 4; sel.eye_color = 4;
        sel.top_style = 5; sel.top_color = 4; sel.top_color_sec = 4;
        sel.bottom_style = 0; sel.bottom_color = 4; sel.bottom_color_sec = 4;
        render("neck_front",   117.5f, 26.0f, 0.0f);
        render("top05_back",   105.0f, 36.0f, 3.14159f);
        sel.top_style = 2;
        render("top02_back",   105.0f, 36.0f, 3.14159f);
        render("top02_back34", 105.0f, 36.0f, 2.55f);
        model.shutdown();
        return 0;
    }
    if (argc > 4 && std::string(argv[4]) == "--expr") {
        // Render full facial expression QA matrix (8 expressions x Front & 3/4 + mouth/skin/hair variants).
        struct ExprDef { const char *tag; uint32_t eye; uint32_t brow; uint32_t mouth; };
        const ExprDef defs[] = {
            {"neutral",   0, 0, 0},
            {"half",      4, 0, 0},
            {"blink",     1, 0, 0},
            {"talk_semi", 0, 0, 1},
            {"talk_open", 0, 0, 2},
            {"happy",     2, 1, 6},
            {"angry",     4, 2, 12},
            {"surprised", 3, 1, 7},
        };
        sel = {};
        sel.hair_style = 0; sel.top_style = 0; sel.eye_color = 2;
        for (const auto &d : defs) {
            expr_eye = d.eye; expr_brow = d.brow; expr_mouth = d.mouth;
            render(std::string("ef_") + d.tag, 127.0f, 25.0f, 0.0f);
            render(std::string("eq_") + d.tag, 127.0f, 25.0f, 0.45f);
        }
        // Variants: mouth_00 vs mouth_01, skin 0 Fair vs skin 3 Deep, hair 0 Brown vs hair 4 Silver
        expr_eye = 0; expr_brow = 0; expr_mouth = 0;
        sel.mouth_style = 0; render("var_m0", 126.5f, 24.0f, 0.18f);
        sel.mouth_style = 1; render("var_m1", 126.5f, 24.0f, 0.18f);
        expr_mouth = 6; // happy open mouth with carmine vs natural
        sel.mouth_style = 0; render("var_m0_open", 126.5f, 24.0f, 0.18f);
        sel.mouth_style = 1; render("var_m1_open", 126.5f, 24.0f, 0.18f);
        expr_eye = 0; expr_brow = 0; expr_mouth = 0; sel.mouth_style = 0;
        sel.skin_color = 0; sel.hair_color = 0; render("var_s0_h0", 127.0f, 25.0f, 0.18f);
        sel.skin_color = 3; sel.hair_color = 0; render("var_s3_h0", 127.0f, 25.0f, 0.18f);
        sel.skin_color = 0; sel.hair_color = 4; render("var_s0_h4", 127.0f, 25.0f, 0.18f);
        sel.skin_color = 3; sel.hair_color = 4; render("var_s3_h4", 127.0f, 25.0f, 0.18f);
        model.shutdown();
        return 0;
    }
    if (argc > 4 && std::string(argv[4]) == "--shading") {
        // Exercise the same light conversion used by the live MC, including the
        // guest centimetre scale, rotated axes, and degenerate-frame fallback.
        const float rotated[16] = {0,0,-0.1f,0, 0,0.1f,0,0, 0.1f,0,0,0, 2,3,4,1};
        const float forward[] = {0,0,1}, zero[] = {0,0,0}, white[] = {1,1,1};
        CharRenderParams test{};
        if (apply_scene_light(test, rotated, zero, white, white) ||
            test.light_dir[0] != 0.30f || test.light_dir[1] != 0.72f || test.light_dir[2] != 0.62f ||
            !apply_scene_light(test, rotated, forward, white, white) ||
            std::abs(test.light_dir[0] + 1) > 1e-5f)
            throw std::runtime_error("invalid scene light transform");
        sel.hair_style = 7;
        sel.top_style = 1;
        sel.top_color_sec = 1;
        for (key = -1; key <= 1; ++key)
            render("key" + std::to_string(key+1), 120, 67, 0);
        key = 0;
        for (int hair : {0, 4}) {
            sel.hair_style = hair;
            for (int dye : {1, 4}) {
                sel.hair_color = dye;
                const auto tag = std::to_string(hair) + std::to_string(dye);
                render("rear" + tag, 121, 71, 3.14159265f);
                render("tie" + tag, 133, 42, hair == 0 ? -1.36f : -1.69f);
            }
        }
        sel.hair_color = 0;
        for (int hair = 0; hair < 8; ++hair) {
            sel.hair_style = hair;
            for (int cap = 0; cap < 5; ++cap) {
                sel.cap_style = cap + 1;
                const auto tag = std::to_string(hair) + std::to_string(cap);
                render("front" + tag, 135, 43, 0);
                render("side" + tag, 135, 43, 1.57079633f);
            }
        }
        model.shutdown();
        return 0;
    }
    for (int i=0; i<6; ++i) {
        sel.top_style = sel.bottom_style = sel.shoes_style = i;
        sel.top_color = sel.bottom_color = sel.shoes_color = i;
        constexpr int accents[] = {1,4,1,2,3,1};
        sel.top_color_sec = sel.bottom_color_sec = sel.shoes_color_sec = accents[i];
        const auto id = std::to_string(i);
        render("look"+id,76,158,0);
        render("top"+id,105,86,0,Icon::Top);
        render("bottom"+id,51,94,0,Icon::Bottom);
        render("shoes"+id,24,88,0.42f,Icon::Shoes);
    }
    sel = {};
    for (int i=0; i<5; ++i) {
        sel.cap_style = i+1;
        sel.hair_style = (i+6)%8;
        sel.top_style = 4;
        const auto id = std::to_string(i);
        render("front"+id,132,49,0);
        render("side"+id,132,49,1.57079633f);
        sel.hair_style = 7;
        render("cap"+id,132,52,0.48f,Icon::Cap);
    }
    model.shutdown();
    return 0;
} catch (HRESULT hr) {
    std::fprintf(stderr,"D3D12 failed %08lx\n",hr);
    return 1;
} catch (const std::exception &e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
