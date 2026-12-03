// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <chrono>

#include "common/common_types.h"

namespace Service {

/// How long a present waits for its frame's fence before it lets the game go on without it.
///
/// A patient wait (Ocarina of Time, which waits for each of its frames) gives a busy GPU thread 15
/// seconds, and 4 more from each time the syncpoint moved. With a flat 4 seconds, entering Hyrule
/// Castle Town built 211 pipelines in 3.9 s; the present gave up as the last one finished, the game
/// ran ahead and passed the values its channels acquire with "equal", and they waited forever.
class FrameWaitDeadline {
public:
    using Clock = std::chrono::steady_clock;

    static constexpr std::chrono::milliseconds Flat{4000};
    static constexpr std::chrono::milliseconds Patient{15000};

    FrameWaitDeadline(Clock::time_point start, u32 syncpoint, bool patient_)
        : deadline{start + (patient_ ? Patient : Flat)}, last_syncpoint{syncpoint},
          patient{patient_} {}

    /// Call while waiting, with the syncpoint's current value.
    void Update(Clock::time_point now, u32 syncpoint) {
        if (patient && syncpoint != last_syncpoint) {
            last_syncpoint = syncpoint;
            deadline = (std::max)(deadline, now + Flat);
        }
    }

    /// Stays valid, and moves with Update, for as long as this object lives.
    const Clock::time_point& Get() const {
        return deadline;
    }

private:
    Clock::time_point deadline;
    u32 last_syncpoint;
    bool patient;
};

} // namespace Service
