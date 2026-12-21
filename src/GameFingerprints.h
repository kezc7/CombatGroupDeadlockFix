#pragma once

// Fingerprints of the game code this plugin depends on, per supported runtime
// (Skyrim AE 1.6.1170, GOG AE 1.6.1179, GOG AE 1.6.659 (experimental), AE 1.7.104 and SE 1.5.97): each function's length and the FNV-1a
// 64-bit hash of its bytes. Install() hashes the live game's code and installs
// only if every fingerprint matches, so the plugin runs only on the exact code
// it was verified against -- without carrying any of the game's code itself.
// The ranges hold no absolute addresses (every operand is RIP-relative or an
// immediate), so no base relocation touches them and the hashes are the same
// wherever the game is loaded.
//
// What the fingerprinted functions do (docs/TECHNICAL.md has the evidence; the
// same on every runtime unless noted; AE 1.6.1179 and AE 1.7.104 use AE 1.6.1170's IDs):
//
// The combat group target check, AE 44706 / SE 43484
// (CombatGroup*, TESObjectREFR*) -> bool:
//   read-locks the group's BSReadWriteLock at +0x160 (call to LockForRead at
//   +0x2E), gets the actor's handle (call to AE 37476 / SE 36477 at +0x3C),
//   scans the group's target array (data at +0x08, count at +0x18, 0xA8-byte
//   entries with the handle first), unlocks (call to UnlockForRead at +0x8C)
//   and returns 0 or 1 in all of eax. Instruction for instruction the same on
//   both runtimes; only the call displacements differ.
//
// BSReadWriteLock::LockForRead, AE 68233 / SE 66976:
//   if this thread is the writer: lock-increment the count and return.
//   Otherwise swap (count & 0x0FFFFFFF) for one more; on a failed swap, retry
//   at once if the count it saw has no writer bit, else Sleep(0) up to 10000
//   times, then Sleep(1), and read the count again.
//
// BSReadWriteLock::LockForWrite, AE 68234 / SE 66977:
//   if this thread is the writer: lock-increment the count and return.
//   Otherwise swap 0 (no readers, no writer) for 0x80000001, sleeping as above
//   between tries; then store this thread's id as the writer, with a fence.
//
// BSReadWriteLock::UnlockForRead, AE 68239 / SE 66982: lock-decrement the count.
//
// BSReadWriteLock::UnlockForWrite, AE 68240 / SE 66983:
//   if the count is 0x80000001: clear the writer, fence, exchange the count
//   for 0; otherwise lock-decrement the count. (SE tests count - 1 ==
//   0x80000000 instead, the same condition, and is 2 bytes longer.)

#include <cstddef>
#include <cstdint>

namespace cgdf::code
{
    struct Fingerprint
    {
        std::size_t   size;
        std::uint64_t hash;  // FNV-1a 64 of the function's bytes
    };

    // A function's Address Library ID on its runtime, and its fingerprint.
    struct Function
    {
        std::uint64_t id;
        Fingerprint   fingerprint;
    };

    struct Runtime
    {
        const char*   name;
        std::uint16_t major, minor, patch;  // the game's version (1, 6, 1170 / 1, 5, 97)
        Function      isGroupTarget;
        Function      lockForRead;
        Function      lockForWrite;
        Function      unlockForRead;
        Function      unlockForWrite;
        std::uint64_t getHandle;  // the handle helper the check calls (not fingerprinted)
    };

    // Read from the 1.6.1170 code (docs/TECHNICAL.md).
    inline constexpr Runtime kAE{
        "AE 1.6.1170", 1, 6, 1170,
        { 44706, { 0xA6, 0x3239568B6498E700 } },
        { 68233, { 0x70, 0x9A7F003A00887109 } },
        { 68234, { 0x7E, 0x9B15381233F14F43 } },
        { 68239, { 0x05, 0xB9FF0DCD992A3E6A } },
        { 68240, { 0x1A, 0x2A3217348DDE53B5 } },
        37476,
    };

    // GOG 1.6.1179, read on 2026-12-19 from its SkyrimSE.exe on disk (the GOG
    // exe has no Steam wrapper), with the IDs from versionlib-1-6-1179-0.bin:
    // the same IDs as 1.6.1170. With every rel32 call and RIP-relative operand
    // pointed back at the same target's 1.6.1170 address (by Address Library
    // ID; the imports Sleep and GetCurrentThreadId by name), all five functions
    // hash to the 1.6.1170 values above: the same code, only placed
    // differently. The unlocks hash the same as they are; the check's three
    // calls go to 68233, 37476 and 68239, as on 1.6.1170.
    inline constexpr Runtime kAEGOG{
        "AE 1.6.1179", 1, 6, 1179,
        { 44706, { 0xA6, 0x8660E0FC6F34150C } },
        { 68233, { 0x70, 0x2D81215ED3E36681 } },
        { 68234, { 0x7E, 0x1C2BF3228F970C06 } },
        { 68239, { 0x05, 0xB9FF0DCD992A3E6A } },
        { 68240, { 0x1A, 0x2A3217348DDE53B5 } },
        37476,
    };

    // GOG 1.6.659 (an experimental build, for a GOG install downgraded to it),
    // read on 2026-12-21 from its SkyrimSE.exe on disk (file version 1.6.659.0,
    // no Steam wrapper), with the IDs from versionlib-1-6-659-0.bin: the same IDs
    // as 1.6.1170. Pointed back at 1.6.1170's addresses as for 1.6.1179 (calls
    // and data by Address Library ID; Sleep and GetCurrentThreadId by import
    // name), all five functions hash to the 1.6.1170 values above, and each is
    // byte for byte 1.6.1179's once both are named the same way. The handle
    // helper 37476 is too. The unlocks hash the same as they are; the check's
    // three calls go to 68233, 37476 and 68239. Both sides of the deadlock
    // (44704, 39515, 39578, 37534, 37533, 38571, 27293, 37759, 33228, 38561,
    // 28722) are 1.6.1179's code the same way (39578 loads its 30.0 constant
    // from a different ID), so the freeze is there too.
    inline constexpr Runtime kAEGOG659{
        "AE 1.6.659", 1, 6, 659,
        { 44706, { 0xA6, 0xE891E0CE6838FCAA } },
        { 68233, { 0x70, 0xC3DF32B449B6F0BD } },
        { 68234, { 0x7E, 0x8F908E8865E0EE73 } },
        { 68239, { 0x05, 0xB9FF0DCD992A3E6A } },
        { 68240, { 0x1A, 0x2A3217348DDE53B5 } },
        37476,
    };

    // Read from the running 1.7.104 game (2026-12-15), the same IDs as 1.6.1170.
    // Every function here, and every function on both sides of the deadlock
    // (44704, 39515, 39578, 37534, 37533, 38571, 27293, 37759, 33228, 38561,
    // 28722, 37476), is instruction for instruction 1.6.1170's once call and data
    // targets are named by Address Library ID (docs/TECHNICAL.md). The lock
    // functions hash the same; the check's hash differs only because its three
    // call displacements do.
    inline constexpr Runtime kAE17{
        "AE 1.7.104", 1, 7, 104,
        { 44706, { 0xA6, 0xCA0433EFBAF0A7B1 } },
        { 68233, { 0x70, 0xD5E21A50D9A54081 } },
        { 68234, { 0x7E, 0x930339D0D28A73BF } },
        { 68239, { 0x05, 0xB9FF0DCD992A3E6A } },
        { 68240, { 0x1A, 0x2A3217348DDE53B5 } },
        37476,
    };

    // Read from the running 1.5.97 game with tools/probe (2026-10-17), and
    // checked against the AE functions in the same probe's AE run.
    inline constexpr Runtime kSE{
        "SE 1.5.97", 1, 5, 97,
        { 43484, { 0xA6, 0x25F74E238D4EC1D6 } },
        { 66976, { 0x70, 0xB125F01BE41E1F6F } },
        { 66977, { 0x7E, 0x706888D3F12AF32D } },
        { 66982, { 0x05, 0xB9FF0DCD992A3E6A } },
        { 66983, { 0x1C, 0xFFCFB3AEE1CDC3AD } },
        36477,
    };

    // The table for an exact game version, or nullptr.
    [[nodiscard]] constexpr const Runtime* ForGame(std::uint16_t a_major, std::uint16_t a_minor, std::uint16_t a_patch) noexcept
    {
        for (const auto* runtime : { &kAE, &kAEGOG, &kAEGOG659, &kAE17, &kSE }) {
            if (runtime->major == a_major && runtime->minor == a_minor && runtime->patch == a_patch) {
                return runtime;
            }
        }
        return nullptr;
    }

    // Where the check calls the functions it relies on (E8 rel32); the same on every runtime.
    inline constexpr std::size_t kIsGroupTargetCallLockForRead = 0x2E;
    inline constexpr std::size_t kIsGroupTargetCallGetHandle = 0x3C;
    inline constexpr std::size_t kIsGroupTargetCallUnlockForRead = 0x8C;

    [[nodiscard]] constexpr std::uint64_t Fnv1a64(const std::uint8_t* a_bytes, std::size_t a_size) noexcept
    {
        std::uint64_t hash = 0xCBF29CE484222325;
        for (std::size_t i = 0; i < a_size; ++i) {
            hash ^= a_bytes[i];
            hash *= 0x100000001B3;
        }
        return hash;
    }

    [[nodiscard]] inline bool Matches(std::uintptr_t a_address, const Fingerprint& a_fingerprint) noexcept
    {
        return Fnv1a64(reinterpret_cast<const std::uint8_t*>(a_address), a_fingerprint.size) == a_fingerprint.hash;
    }
}
