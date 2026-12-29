// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>
#include <span>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/perf_stats.h"

TEST_CASE("Frame time summary reports the rate and the slow frames", "[core][perf_stats]") {
    std::array<double, 100> times;
    times.fill(20.0);
    times[3] = 100.0;
    times[50] = 40.0;
    const Core::FrameTimeSummary summary = Core::SummarizeFrameTimes(times);
    CHECK(summary.fps == Catch::Approx(100000.0 / 2100.0));
    CHECK(summary.p50 == 20.0);
    CHECK(summary.p90 == 20.0);
    CHECK(summary.p99 == 40.0);
    CHECK(summary.max == 100.0);
    CHECK(Core::SummarizeFrameTimes(std::span<double>{}).fps == 0.0);
}
