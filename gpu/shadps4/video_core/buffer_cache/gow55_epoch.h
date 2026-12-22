// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <atomic>
#include <cstdint>

// Only for the 16-byte pipelined HDR ticket. Hash collisions invalidate
// conservatively. Unknown ranges and large remaps invalidate every ticket.
struct Gow55Epoch {
    using U = std::uint64_t;
    static constexpr U Count=256, Shift=16;
    std::array<std::atomic<U>,Count> buckets{};
    std::atomic<U> global{0};
    void touch(U address,U bytes) {
        if (!bytes || bytes-1>UINT64_MAX-address || bytes>=(Count-1)<<Shift) {
            global.fetch_add(1,std::memory_order_release);
            return;
        }
        const U end=(address+bytes-1)>>Shift;
        for (U i=address>>Shift;i<=end;++i)
            buckets[i%Count].fetch_add(1,std::memory_order_release);
    }
    U token(U address) const {
        const U i=address>>Shift;
        U value=global.load(std::memory_order_acquire)+buckets[i%Count].load(std::memory_order_acquire);
        if ((address&65535)>65520)
            value+=buckets[(i+1)%Count].load(std::memory_order_acquire);
        return value;
    }
};
