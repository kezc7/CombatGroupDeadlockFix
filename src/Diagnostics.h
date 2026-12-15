#pragma once

// Explaining a failed fingerprint. A hook almost always starts by jumping
// away, so the first instruction of the function says which case it is: a
// jump means another plugin hooked it (and the jump's target says which
// one); anything else means the code itself differs, as in a modified or
// different game executable. Only the jump forms hooking libraries write are
// decoded. Kept free of CommonLib and Windows so tests/runtimetest can check
// it on made-up bytes.

#include <cstddef>
#include <cstdint>

namespace cgdf::diag
{
    enum class JumpKind
    {
        kNone,      // not a jump: the code differs
        kDirect,    // target is the destination
        kIndirect,  // target is a slot holding the destination (jmp [rip + d])
    };

    struct Jump
    {
        JumpKind      kind = JumpKind::kNone;
        std::uint64_t target = 0;
    };

    namespace detail
    {
        constexpr std::uint64_t Read(const std::uint8_t* a_bytes, std::size_t a_size) noexcept
        {
            std::uint64_t value = 0;
            for (std::size_t i = a_size; i-- > 0;) {
                value = (value << 8) | a_bytes[i];
            }
            return value;
        }

        constexpr std::int64_t Signed(std::uint64_t a_value, std::size_t a_size) noexcept
        {
            const auto shift = 64 - 8 * a_size;
            return static_cast<std::int64_t>(a_value << shift) >> shift;
        }
    }

    // The jump at a_address, whose first a_size bytes are a_bytes (14 or more
    // for every form to be recognised).
    //   E9 rel32                  jmp rel32
    //   EB rel8                   jmp rel8
    //   FF 25 disp32              jmp [rip + disp32]   (SKSE's trampoline, safetyhook)
    //   48 B8+r imm64 FF E0+r     mov r64, imm64; jmp r64   (rax..rdi)
    //   49 B8+r imm64 41 FF E0+r  mov r64, imm64; jmp r64   (r8..r15)
    // (e.g. 48 B8 .. FF E0 for rax, 48 BA .. FF E2 for rdx, 49 BB .. 41 FF E3 for r11)
    constexpr Jump Decode(std::uint64_t a_address, const std::uint8_t* a_bytes, std::size_t a_size) noexcept
    {
        using detail::Read;
        using detail::Signed;
        if (a_size >= 5 && a_bytes[0] == 0xE9) {
            return { JumpKind::kDirect, a_address + 5 + static_cast<std::uint64_t>(Signed(Read(a_bytes + 1, 4), 4)) };
        }
        if (a_size >= 2 && a_bytes[0] == 0xEB) {
            return { JumpKind::kDirect, a_address + 2 + static_cast<std::uint64_t>(Signed(a_bytes[1], 1)) };
        }
        if (a_size >= 6 && a_bytes[0] == 0xFF && a_bytes[1] == 0x25) {
            return { JumpKind::kIndirect, a_address + 6 + static_cast<std::uint64_t>(Signed(Read(a_bytes + 2, 4), 4)) };
        }
        if (a_size >= 12 && (a_bytes[0] == 0x48 || a_bytes[0] == 0x49) && (a_bytes[1] & 0xF8) == 0xB8) {
            const std::uint8_t reg = a_bytes[1] & 0x07;  // the low 3 bits of the register; 0x49 adds 8
            const bool         high = a_bytes[0] == 0x49;
            const bool         jumps = high ? (a_size >= 13 && a_bytes[10] == 0x41 && a_bytes[11] == 0xFF && a_bytes[12] == (0xE0 | reg)) :
                                              (a_bytes[10] == 0xFF && a_bytes[11] == (0xE0 | reg));
            if (jumps) {
                return { JumpKind::kDirect, Read(a_bytes + 2, 8) };
            }
        }
        return {};
    }
}
