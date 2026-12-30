// SPDX-FileCopyrightText: Copyright 2020 yuzu Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/common_types.h"

namespace Common {

struct MemoryInfo {
    u64 TotalPhysicalMemory{};
    u64 TotalSwapMemory{};
};

struct MemoryUse {
    u64 available{};
    u64 page_faults{};
};

[[nodiscard]] const MemoryInfo& GetMemInfo();

[[nodiscard]] u64 AvailablePhysicalMemory();
[[nodiscard]] MemoryUse ReadMemoryUse();

[[nodiscard]] constexpr bool HasSpareMemory(u64 total, u64 available) {
    constexpr u64 GiB = u64{1} << 30;
    const u64 low = total / 10 > GiB ? total / 10 : GiB;
    return total == 0 || available == 0 || available >= low + GiB / 2;
}

[[nodiscard]] bool SpareMemoryNow();

}
