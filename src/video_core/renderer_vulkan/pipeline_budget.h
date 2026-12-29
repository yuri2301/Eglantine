// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstddef>

#include "common/common_types.h"

namespace Vulkan {

constexpr u64 EstimatedBytesPerPipeline = 512 * 1024;
constexpr u64 MinRamForPipelineBudget = u64{15} << 30;

[[nodiscard]] constexpr size_t PipelineBudget(u64 host_ram, bool memory_low) noexcept {
    if (host_ram < MinRamForPipelineBudget) {
        return 0;
    }
    const u64 budget = std::min<u64>(host_ram / 16, u64{2} << 30) / EstimatedBytesPerPipeline;
    return static_cast<size_t>(memory_low ? budget / 2 : budget);
}

}
