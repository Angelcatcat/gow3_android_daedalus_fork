// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>

namespace GowGraphicsLog {
enum Kind : unsigned { EmptyBuffer, ShortBuffer, EmptyTexture, InvalidTexture, MissingPage, Table, Count };
inline constexpr const char* names[] = {"empty-buffer", "short-buffer", "empty-texture",
                                        "invalid-texture", "dma-miss", "image-table"};
inline constexpr const char* stages[] = {"fragment", "tess-control", "tess-eval",
                                         "vertex", "geometry", "compute", "other"};
inline std::atomic<unsigned> totals[Count]{}, examples[Count]{}, packets{}, window{};
inline std::atomic<std::uint64_t> recorded[Count][256]{};

// A null binding may be intentional. Record the descriptor's missing-word mask
// separately. Sample distinct slots instead of printing per draw.
inline void Record(Kind kind, unsigned stage, std::uint64_t hash, unsigned slot,
                   std::uint64_t addr, std::uint64_t requested, std::uint64_t bound,
                   unsigned missing = 0) {
    using namespace std;
    totals[kind].fetch_add(1, memory_order_relaxed);
    if (examples[kind].load(memory_order_relaxed) >= 64) return;
    const uint64_t key = (hash * 0x9e3779b97f4a7c15ULL ^ (uint64_t(slot) << 16) ^
                          (uint64_t(stage) << 8) ^ missing ^
                          (kind == MissingPage ? (addr >> 14) : kind == Table ? addr : 0)) | (1ULL << 63);
    auto& last = recorded[kind][(key ^ (key >> 16) ^ (key >> 32)) & 255];
    if (last.load(memory_order_relaxed) == key || last.exchange(key, memory_order_relaxed) == key)
        return;
    if (examples[kind].fetch_add(1, memory_order_relaxed) >= 64) return;
    fprintf(stderr, "GOW2018 bind: window=%u kind=%s stage=%s hash=%#llx slot=%u addr=%#llx requested=%llu bound=%llu missingMask=%#x\n",
            window.load(memory_order_relaxed), names[kind], stages[stage < 6 ? stage : 6],
            (unsigned long long)hash, slot, (unsigned long long)addr,
            (unsigned long long)requested, (unsigned long long)bound, missing);
}
template<class Fetch>
inline unsigned Missing(const Fetch& fetch, unsigned count) {
    unsigned result = 0;
    for (unsigned i=0; i<count; ++i)
        if (fetch.offsets[i] == 0xffffu) result |= 1u << i;
    return result;
}
inline void Report() {
    using namespace std;
    const auto n = window.fetch_add(1, memory_order_relaxed);
    unsigned values[Count]{};
    for (unsigned i = 0; i < Count; ++i) values[i] = totals[i].exchange(0, memory_order_relaxed);
    fprintf(stderr, "GOW2018 window: id=%u emptyBuf=%u shortened=%u emptyTex=%u invalidTex=%u dmaPages=%u tableBinds=%u queueReg=%u\n",
            n, values[0], values[1], values[2], values[3], values[4], values[5],
            packets.exchange(0, memory_order_relaxed));
}
} // namespace GowGraphicsLog
