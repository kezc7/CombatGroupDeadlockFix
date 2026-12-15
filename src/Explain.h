#pragma once

// Explaining a failed install check, in words a player can paste into a
// report: whether the function was hooked (and into which DLL) or its code
// differs. Uses Windows only (no CommonLib), so tests/runtimetest can run it
// on code it builds itself. Only runs when a check has already failed.

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <string>

#include <Windows.h>

#include "Diagnostics.h"

namespace cgdf::diag
{
    inline std::string Hex(std::uintptr_t a_address, std::size_t a_size)
    {
        std::string out;
        for (std::size_t i = 0; i < a_size; ++i) {
            out += std::format("{}{:02X}", i ? " " : "", *reinterpret_cast<const std::uint8_t*>(a_address + i));
        }
        return out;
    }

    // Committed, readable memory: a jump's target may point anywhere.
    inline bool Readable(std::uintptr_t a_address, std::size_t a_size)
    {
        MEMORY_BASIC_INFORMATION info{};
        if (VirtualQuery(reinterpret_cast<const void*>(a_address), &info, sizeof(info)) == 0 || info.State != MEM_COMMIT ||
            (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
            return false;
        }
        return a_address + a_size <= reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
    }

    // The file name of the module an address is in, or empty.
    inline std::string ModuleOf(std::uintptr_t a_address)
    {
        HMODULE module = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCWSTR>(a_address), &module)) {
            return {};
        }
        wchar_t path[MAX_PATH]{};
        if (GetModuleFileNameW(module, path, MAX_PATH) == 0) {
            return {};
        }
        return std::filesystem::path(path).filename().string();
    }

    // Why code at a_address isn't what was verified. A hook begins with a
    // jump: follow it (through trampolines, which sit outside any module)
    // until it lands in a module, and name that module. Anything else means
    // the code itself differs.
    inline std::string Explain(std::uintptr_t a_address, bool a_callSite)
    {
        const auto game = ModuleOf(a_address);
        auto       at = a_address;
        bool       jumped = false;
        // A rewritten call site still calls (E8), just somewhere else.
        if (a_callSite && *reinterpret_cast<const std::uint8_t*>(a_address) == 0xE8) {
            std::int32_t rel = 0;
            std::memcpy(&rel, reinterpret_cast<const void*>(a_address + 1), sizeof(rel));
            at = a_address + 5 + rel;
            jumped = true;
            if (const auto module = ModuleOf(at); !module.empty() && module != game) {
                return std::format("it has been redirected: it now calls into {}", module);
            }
        }
        for (int hop = 0; hop < 4; ++hop) {
            if (!Readable(at, 14)) {
                break;
            }
            const auto jump = Decode(at, reinterpret_cast<const std::uint8_t*>(at), 14);
            if (jump.kind == JumpKind::kNone) {
                break;
            }
            auto next = jump.target;
            if (jump.kind == JumpKind::kIndirect) {
                if (!Readable(next, 8)) {
                    return std::format("it jumps through an unreadable pointer at {:X}", next);
                }
                next = *reinterpret_cast<const std::uintptr_t*>(next);
            }
            jumped = true;
            at = next;
            if (const auto module = ModuleOf(at); !module.empty() && module != game) {
                return std::format("it has been hooked: it now jumps into {}", module);
            }
        }
        if (jumped) {
            if (const auto module = ModuleOf(at); !module.empty() && module == game) {
                return "it has been changed: it now goes elsewhere in the game's own code";
            }
            // Code generated at runtime (a hooking library's stub), not in any
            // DLL: show how it starts, so a report shows where it goes next.
            return std::format("it has been hooked: it now jumps to {:X}, code generated at runtime outside any DLL{}", at,
                               Readable(at, 16) ? std::format(", which starts {}", Hex(at, 16)) : std::string{});
        }
        return "it isn't hooked, but the code itself differs: a different or modified SkyrimSE.exe?";
    }
}
