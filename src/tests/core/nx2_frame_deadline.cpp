// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "core/hle/service/nx2_frame_deadline.h"

TEST_CASE("A patient frame wait outlasts a busy GPU thread", "[nx2]") {
    using Service::FrameWaitDeadline;
    using namespace std::chrono_literals;
    const FrameWaitDeadline::Clock::time_point start{100s};

    // Other games: 4 seconds, whatever the syncpoint does.
    FrameWaitDeadline flat{start, 10, false};
    CHECK(flat.Get() == start + 4s);
    flat.Update(start + 3s, 11);
    CHECK(flat.Get() == start + 4s);

    // Castle Town: nothing moves for over 4 seconds, then the fence is reached.
    FrameWaitDeadline patient{start, 10, true};
    patient.Update(start + 4100ms, 10);
    CHECK(patient.Get() == start + 15s);

    // Progress never shortens the wait, and extends it once it runs late.
    patient.Update(start + 5s, 11);
    CHECK(patient.Get() == start + 15s);
    patient.Update(start + 14s, 12);
    CHECK(patient.Get() == start + 18s);

    // Without progress it still ends.
    patient.Update(start + 17s, 12);
    CHECK(patient.Get() == start + 18s);
}
