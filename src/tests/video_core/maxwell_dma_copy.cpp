// SPDX-FileCopyrightText: Copyright 2026 Eglantine Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <span>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "common/page_table.h"
#include "common/scope_exit.h"
#include "core/core.h"
#include "core/device_memory.h"
#include "core/hle/kernel/k_process.h"
#include "core/hle/kernel/kernel.h"
#include "core/memory.h"
#include "tests/core/system_test_context.h"
#include "video_core/engines/maxwell_dma.h"
#include "video_core/host1x/host1x.h"
#include "video_core/memory_manager.h"
#include "video_core/renderer_null/null_rasterizer.h"
#include "video_core/textures/decoders.h"

namespace {

constexpr u64 AreaBytes = 16ULL << 20;
constexpr GPUVAddr PitchArea = 0x1000'0000;
constexpr GPUVAddr TiledArea = 0x2000'0000;
constexpr u32 PitchToTiled = 1U << 7;
constexpr u32 TiledToPitch = 1U << 8;
constexpr u32 MultiLine = 1U << 9;

struct Image {
    u32 width;
    u32 height;
    u32 block_height;
};

u64 TiledKindAddress(u64 address) {
    u64 result = address & ~0x1f0ULL;
    result |= (address & 0x40) >> 2;
    result |= (address & 0x10) << 1;
    result |= (address & 0x180) >> 1;
    result |= (address & 0x20) << 3;
    return result;
}

struct CopyFixture {
    ScopedSystemTestContext context;
    Core::System system;
    Core::DeviceMemory physical;
    Tegra::MaxwellDeviceMemoryManager device_memory{physical};
    Tegra::MemoryManager memory{system, device_memory, 32, 1ULL << 31};
    Null::RasterizerNull rasterizer{system.GPU()};
    Tegra::Engines::MaxwellDMA dma{memory};
    std::unique_ptr<Kernel::KProcess> process;
    Core::Asid asid{};
    u8* backing{};

    CopyFixture() {
        system.Initialize();
        process = std::make_unique<Kernel::KProcess>(system.Kernel());
        auto& table = process->GetPageTable().GetImpl();
        table.Resize(28, 12);
        constexpr VAddr virtual_base = 0x100000;
        constexpr DAddr device_base = 0x100'0000;
        backing = physical.GetPointerFromRaw<u8>(0x100'0000);
        for (u64 page = 0; page < 2 * AreaBytes >> 12; ++page) {
            table.entries.GetAndFault((virtual_base >> 12) + page)
                .Store(false, Common::PageType::Memory, 1,
                       reinterpret_cast<uintptr_t>(backing) - virtual_base);
        }
        process->GetMemory().SetCurrentPageTable(*process);
        asid = device_memory.RegisterProcess(&process->GetMemory());
        device_memory.BindInterface(&rasterizer);
        device_memory.Map(device_base, virtual_base, 2 * AreaBytes, asid);
        memory.BindRasterizer(&rasterizer);
        memory.Map(PitchArea, device_base, AreaBytes, Tegra::PTEKind::PITCH, true);
        memory.Map(TiledArea, device_base + AreaBytes, AreaBytes, Tegra::PTEKind::GENERIC_16BX2,
                   true);
        dma.BindRasterizer(&rasterizer);
    }

    ~CopyFixture() {
        device_memory.Unmap(0x100'0000, 2 * AreaBytes);
        device_memory.UnregisterProcess(asid);
        system.Kernel().UnregisterKernelObject(process.get());
    }

    std::span<u8> Pitch() {
        return {backing, AreaBytes};
    }
    std::span<u8> Tiled() {
        return {backing + AreaBytes, AreaBytes};
    }
    void Fill(u32 seed) {
        std::mt19937_64 random{seed};
        for (u64 i = 0; i < 2 * AreaBytes; i += 8) {
            const u64 value = random();
            std::memcpy(backing + i, &value, sizeof(value));
        }
    }
    void Set(u32 offset, u32 value) {
        dma.CallMethod(system, offset / 4, value, true);
    }
    void Copy(GPUVAddr from, GPUVAddr to, u32 length, u32 launch) {
        Set(0x400, static_cast<u32>(from >> 32));
        Set(0x404, static_cast<u32>(from));
        Set(0x408, static_cast<u32>(to >> 32));
        Set(0x40C, static_cast<u32>(to));
        Set(0x418, length);
        Set(0x300, launch);
    }
    void Describe(u32 base, const Image& image, u32 x, u32 y) {
        Set(base, image.block_height << 4);
        Set(base + 4, image.width);
        Set(base + 8, image.height);
        Set(base + 12, 1);
        Set(base + 16, 0);
        Set(base + 20, x | (y << 16));
    }
};

double Milliseconds(auto&& work) {
    const auto start = std::chrono::steady_clock::now();
    work();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
        .count();
}

}

TEST_CASE("Copies between pitch and tiled memory kinds move every 16 bytes to its place",
          "[video_core][maxwell_dma]") {
    CopyFixture f;
    std::mt19937 random{0x0d3a};
    for (u32 round = 0; round < 60; ++round) {
        const u64 pitch_offset = (random() % 0x4000) * 16;
        const u64 tiled_offset = (random() % 0x4000) * 16;
        const u32 length = (1 + random() % (round % 3 == 0 ? 64 : 0x3000)) * 16;
        const bool to_tiled = round % 2 == 0;
        CAPTURE(round, pitch_offset, tiled_offset, length, to_tiled);
        f.Fill(round);
        std::vector<u8> pitch(f.Pitch().begin(), f.Pitch().end());
        std::vector<u8> tiled(f.Tiled().begin(), f.Tiled().end());
        for (u32 i = 0; i < length; i += 16) {
            u8* const in_pitch = pitch.data() + pitch_offset + i;
            u8* const in_tiled = tiled.data() + TiledKindAddress(tiled_offset + i);
            std::memcpy(to_tiled ? in_tiled : in_pitch, to_tiled ? in_pitch : in_tiled, 16);
        }
        if (to_tiled) {
            f.Copy(PitchArea + pitch_offset, TiledArea + tiled_offset, length, 2);
        } else {
            f.Copy(TiledArea + tiled_offset, PitchArea + pitch_offset, length, 2);
        }
        REQUIRE(std::ranges::equal(pitch, f.Pitch()));
        REQUIRE(std::ranges::equal(tiled, f.Tiled()));
    }
    std::printf("tiled kind copy of 4 MiB: %.1f ms\n", Milliseconds([&] {
        f.Copy(PitchArea, TiledArea, 4U << 20, 2);
    }));
}

TEST_CASE("Strip copies of a tiled image change only their own lines",
          "[video_core][maxwell_dma]") {
    CopyFixture f;
    std::mt19937 random{0x57219};
    for (u32 round = 0; round < 60; ++round) {
        const Image image{static_cast<u32>(1 + random() % 64) * 16,
                          static_cast<u32>(1 + random() % 700), static_cast<u32>(random() % 6)};
        const u32 y = random() % image.height;
        const u32 lines = 1 + random() % (image.height - y);
        const u32 x = random() % (image.width / 16) * 16;
        const u32 length = (1 + random() % ((image.width - x) / 16)) * 16;
        const bool to_tiled = round % 2 == 0;
        CAPTURE(round, image.width, image.height, image.block_height, x, y, length, lines);
        f.Fill(round);
        std::vector<u8> pitch(f.Pitch().begin(), f.Pitch().end());
        std::vector<u8> tiled(f.Tiled().begin(), f.Tiled().end());
        const size_t size =
            Tegra::Texture::CalculateSize(true, 1, image.width, image.height, 1, image.block_height, 0);
        const bool native = f.memory.UsesNativeTiling();
        if (to_tiled) {
            Tegra::Texture::SwizzleSubrect(std::span{tiled}.first(size), pitch, 1, image.width,
                                           image.height, 1, x, y, length, lines,
                                           image.block_height, 0, 1024, native);
        } else {
            Tegra::Texture::UnswizzleSubrect(pitch, std::span{tiled}.first(size), 1, image.width,
                                             image.height, 1, x, y, length, lines,
                                             image.block_height, 0, 1024, native);
        }
        f.Set(0x410, 1024);
        f.Set(0x414, 1024);
        f.Set(0x41C, lines);
        f.Describe(to_tiled ? 0x70C : 0x728, image, x, y);
        if (to_tiled) {
            f.Copy(PitchArea, TiledArea, length, 2 | PitchToTiled | MultiLine);
        } else {
            f.Copy(TiledArea, PitchArea, length, 2 | TiledToPitch | MultiLine);
        }
        REQUIRE(std::ranges::equal(pitch, f.Pitch()));
        REQUIRE(std::ranges::equal(tiled, f.Tiled()));
    }
    const Image large{4096, 4096, 4};
    std::printf("16 MiB image in strips of 32 lines: %.1f ms\n", Milliseconds([&] {
        for (u32 line = 0; line < large.height; line += 32) {
            f.Set(0x410, 4096);
            f.Set(0x41C, 32);
            f.Describe(0x70C, large, 0, line);
            f.Copy(PitchArea + line * 4096, TiledArea, 4096, 2 | PitchToTiled | MultiLine);
        }
    }));
}
