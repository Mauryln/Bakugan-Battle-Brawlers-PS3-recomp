#pragma once

#include <d3d12.h>
#include <wrl/client.h>
#include <vector>
#include "load_profile.h"

namespace bakugan::native_char {

// Own staging buffers until the entire character is resident. Only the loader
// waits on this fence. No backend allocator or frame fence is reset here.
struct CharUploadBatch {
    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> allocator;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commands;
    Microsoft::WRL::ComPtr<ID3D12Fence> fence;
    std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> staging;

    bool begin(ID3D12Device *device) {
        constexpr auto type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        return SUCCEEDED(device->CreateCommandAllocator(type, IID_PPV_ARGS(&allocator))) &&
               SUCCEEDED(device->CreateCommandList(0, type, allocator.Get(), nullptr, IID_PPV_ARGS(&commands))) &&
               SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
    }

    bool submit(ID3D12CommandQueue *queue) {
        LoadProfile timer;
        if (FAILED(commands->Close())) return false;
        ID3D12CommandList *lists[] = {commands.Get()};
        queue->ExecuteCommandLists(1, lists);
        if (FAILED(queue->Signal(fence.Get(), 1))) return false;
        if (fence->GetCompletedValue() < 1 && FAILED(fence->SetEventOnCompletion(1, nullptr))) {
            // If event registration failed, still keep all staging resources alive.
            while (fence->GetCompletedValue() < 1) Sleep(1);
        }
        timer.mark("submit_wait");
        return fence->GetCompletedValue() == 1;
    }
};

} // namespace bakugan::native_char
