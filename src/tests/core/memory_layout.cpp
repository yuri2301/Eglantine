// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <memory>

#include <catch2/catch_test_macros.hpp>

#include "common/settings.h"
#include "core/core.h"
#include "core/device_memory.h"
#include "core/frontend/emu_window.h"
#include "core/hle/kernel/board/nintendo/nx/k_system_control.h"
#include "core/hle/service/am/applet_manager.h"
#include "tests/core/system_test_context.h"

namespace {

class TestWindow final : public Core::Frontend::EmuWindow {
public:
    std::unique_ptr<Core::Frontend::GraphicsContext> CreateSharedContext() const override {
        return {};
    }
    bool IsShown() const override {
        return false;
    }
};

}

TEST_CASE("A start after a failed start gets the memory its layout asks for",
          "[core][memory_layout]") {
    ScopedSystemTestContext context;
    TestWindow window;
    Core::System system;
    system.Initialize();
    const auto backing_matches_after_start = [&](Settings::MemoryLayout layout) {
        Settings::values.memory_layout_mode.SetValue(layout);
        Service::AM::FrontendAppletParameters params{};
        CHECK(system.Load(window, "missing-program", params) !=
              Core::SystemResultStatus::Success);
        return system.DeviceMemory().buffer.BackingSize() ==
               Kernel::Board::Nintendo::Nx::KSystemControl::Init::GetIntendedMemorySize();
    };
    CHECK(backing_matches_after_start(Settings::MemoryLayout::Memory_8Gb));
    CHECK(backing_matches_after_start(Settings::MemoryLayout::Memory_12Gb));
    CHECK(backing_matches_after_start(Settings::MemoryLayout::Memory_8Gb));
    CHECK(backing_matches_after_start(Settings::MemoryLayout::Memory_4Gb));
}
