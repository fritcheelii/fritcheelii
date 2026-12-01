// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: Copyright 2020 yuzu Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

#include "common/alignment.h"
#include "common/common_types.h"
#include "common/div_ceil.h"
#include "common/assert.h"
#include "core/memory.h"
#include "video_core/memory_manager.h"
#include "video_core/rasterizer_interface.h"

namespace VideoCommon {

template <typename T, typename Id = u32>
class DescriptorTable {
public:
    [[nodiscard]] bool Synchronize(GPUVAddr gpu_addr, u32 limit) noexcept {
        bool ret = !(current_gpu_addr == gpu_addr && current_limit == limit);
        if (ret) {
            Refresh(gpu_addr, limit);
        }
        return ret;
    }

    void Invalidate() noexcept {
        // Cleared on the next read: the texture cache invalidates every channel's tables for
        // each image it deletes, dozens of times a frame while its collector runs.
        invalidated = true;
        ++changes;
    }

    std::span<Id> LiveBoundIds() noexcept {
        return std::span{bound_ids}.first(
            (std::min)(bound_ids.size(), size_t{current_limit} + 1));
    }

    template <class MemoryManager>
    void SyncHostPages(const MemoryManager& gpu_memory) noexcept {
        const u64 serial = gpu_memory.HostPointerSerial();
        if (cached_host_serial == serial && cached_memory_id == &gpu_memory &&
            !page_hosts.empty()) {
            return;
        }
        cached_host_serial = serial;
        cached_memory_id = &gpu_memory;
        const size_t base_offset = static_cast<size_t>(current_gpu_addr & Core::Memory::YUZU_PAGEMASK);
        const size_t total_bytes = base_offset + (size_t{current_limit} + 1) * sizeof(T);
        const size_t num_pages = Common::DivCeil(total_bytes, Core::Memory::YUZU_PAGESIZE);
        if (num_pages <= 131072) {
            page_hosts.assign(num_pages, nullptr);
        } else {
            page_hosts.clear();
        }
    }

    template <class MemoryManager>
    [[nodiscard]] std::pair<const T*, bool> ReadRef(const MemoryManager& gpu_memory,
                                                      u32 index) noexcept {
        DEBUG_ASSERT(index <= current_limit);
        if (invalidated) {
            ClearReadDescriptors();
            invalidated = false;
        }
        const GPUVAddr gpu_addr = current_gpu_addr + index * sizeof(T);
        const u8* const host = LookupHostPtr(gpu_memory, gpu_addr);
        const u64 bit = 1ULL << (index % 64);
        u64& word = read_descriptors[index / 64];
        const bool was_read = (word & bit) != 0;
        if (was_read && host != nullptr) {
            if (std::memcmp(host, &descriptors[index], sizeof(T)) == 0) {
                return {&descriptors[index], false};
            }
            std::memcpy(std::addressof(descriptors[index]), host, sizeof(T));
            return {&descriptors[index], true};
        }
        T temp;
        if (host != nullptr) {
            std::memcpy(std::addressof(temp), host, sizeof(T));
        } else {
            gpu_memory.ReadBlockUnsafe(gpu_addr, std::addressof(temp), sizeof(T));
        }
        const bool is_new = !was_read || temp != descriptors[index];
        if (!was_read) {
            word |= bit;
        }
        if (is_new) {
            descriptors[index] = temp;
        }
        return {&descriptors[index], is_new};
    }

    template <class MemoryManager>
    [[nodiscard]] std::pair<T, bool> Read(const MemoryManager& gpu_memory, u32 index) noexcept {
        SyncHostPages(gpu_memory);
        const auto [ptr, is_new] = ReadRef(gpu_memory, index);
        return {*ptr, is_new};
    }

    void Refresh(GPUVAddr gpu_addr, u32 limit) noexcept {
        current_gpu_addr = gpu_addr;
        current_limit = limit;
        ++changes;
        cached_host_serial = 0;
        cached_memory_id = nullptr;
        page_hosts.clear();
        // Mario Brothership reallocates a lot of times, so use aggressive pre-alloc sizes
        // std::vector<T> by default uses quadratic growth, but that isn't even enough to satisfy brothership
        const size_t num_descriptors = ((limit + 0x80000) & (~0x7ffff)) + 1;
        read_descriptors.resize(Common::DivCeil(num_descriptors, 64U));
        ClearReadDescriptors();
        invalidated = false;
        //
        descriptors.resize(num_descriptors);
        bound_ids.resize(num_descriptors, Id{0});
    }

    std::vector<u64> read_descriptors;
    std::vector<T> descriptors;
    std::vector<Id> bound_ids;
    std::vector<const u8*> page_hosts;
    GPUVAddr current_gpu_addr{};
    u64 cached_host_serial{};
    const void* cached_memory_id{};
    u32 current_limit{};
    bool invalidated{}; ///< read_descriptors is to be cleared before the next read
    /// Bumped by every Invalidate and Refresh: the ids and descriptors read before are only good
    /// while it stays the same.
    u64 changes{};

private:
    template <class MemoryManager>
    [[nodiscard]] const u8* LookupHostPtr(const MemoryManager& gpu_memory,
                                          GPUVAddr gpu_addr) noexcept {
        const size_t page_off = static_cast<size_t>(gpu_addr & Core::Memory::YUZU_PAGEMASK);
        if (page_off + sizeof(T) > Core::Memory::YUZU_PAGESIZE) {
            return nullptr;
        }
        if (page_hosts.empty()) {
            return gpu_memory.GetPointer(gpu_addr);
        }
        const size_t page_idx =
            static_cast<size_t>((gpu_addr >> Core::Memory::YUZU_PAGEBITS) -
                                (current_gpu_addr >> Core::Memory::YUZU_PAGEBITS));
        if (page_idx >= page_hosts.size()) {
            return gpu_memory.GetPointer(gpu_addr);
        }
        const u8* page_ptr = page_hosts[page_idx];
        if (page_ptr == nullptr) [[unlikely]] {
            page_ptr = gpu_memory.GetPointer(gpu_addr & ~GPUVAddr{Core::Memory::YUZU_PAGEMASK});
            page_hosts[page_idx] =
                page_ptr != nullptr ? page_ptr : reinterpret_cast<const u8*>(uintptr_t{1});
        }
        if (reinterpret_cast<uintptr_t>(page_ptr) <= uintptr_t{1}) {
            return nullptr;
        }
        return page_ptr + page_off;
    }

    void ClearReadDescriptors() noexcept {
        // Reserved capacity is not addressable. A later limit increase clears its new range.
        const size_t words = (std::min)(read_descriptors.size(), size_t{current_limit} / 64 + 1);
        std::fill_n(read_descriptors.begin(), words, u64{0});
        const size_t ids = (std::min)(bound_ids.size(), size_t{current_limit} + 1);
        std::fill_n(bound_ids.begin(), ids, Id{0});
    }
};

} // namespace VideoCommon
