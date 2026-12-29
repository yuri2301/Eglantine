// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "video_core/renderer_vulkan/pipeline_budget.h"

TEST_CASE("Unused pipelines stay within half the budget while memory is low",
          "[video_core][pipeline_budget]") {
    using Vulkan::PipelineBudget;
    constexpr u64 GiB = u64{1} << 30;
    STATIC_REQUIRE(PipelineBudget(0, false) == 0);
    STATIC_REQUIRE(PipelineBudget(8 * GiB, false) == 0);
    STATIC_REQUIRE(PipelineBudget(8 * GiB, true) == 0);
    STATIC_REQUIRE(PipelineBudget(16 * GiB, false) == 2048);
    STATIC_REQUIRE(PipelineBudget(16 * GiB, true) == 1024);
    STATIC_REQUIRE(PipelineBudget(64 * GiB, false) == 4096);
}
