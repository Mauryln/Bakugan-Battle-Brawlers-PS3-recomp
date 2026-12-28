#pragma once

#include <cstddef>
#include <cstdint>

namespace arena31::runtime {

struct RuntimeHost {
    uint8_t *vm_base = nullptr;
    size_t vm_size = 0;
    uint32_t (*port_va)(uint32_t eu_va) = nullptr;
    void (*log)(int level, const char *message) = nullptr;
};

void run_session(const RuntimeHost *host, uint32_t bank_mask);

} // namespace arena31::runtime
