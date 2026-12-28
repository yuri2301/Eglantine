// SPDX-FileCopyrightText: Copyright 2026 Vortex727 (FUKKO)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "video_core/upscaler.h"

#include "common/settings.h"

namespace VideoCore::Upscaler {

Settings::Upscaler Effective() {
    return ResolveGameNetwork(Settings::values.upscaler.GetValue(),
                              Settings::values.nvidia_dlss.GetValue());
}

void ResetSession() noexcept {}

}
