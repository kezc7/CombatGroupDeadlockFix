// Tests the per-runtime tables (src/GameFingerprints.h). No game code is
// used or shipped here: only Address Library IDs, lengths and hashes.
//
// What this shows: the AE table is exactly 1.0.1's (AE behaviour unchanged),
// the SE table holds the values read from the running 1.5.97 game with
// tools/probe, the AE 1.7.104 table the values read from the running 1.7.104
// game, the GOG AE 1.6.1179 and 1.6.659 tables the values read from their exes on disk,
// the plugin picks a table only for those five exact versions,
// the fingerprint hash is FNV-1a 64, and SE's UnlockForWrite test is the same
// condition as AE's for every count, and the hook decoder (src/Diagnostics.h)
// reads each jump form it knows (on made-up bytes). What it doesn't: that the live game
// matches (Install() checks that at load) or anything about the deadlock.

#include <cstdint>
#include <cstring>
#include <string>
#include <cstdio>
#include <string_view>

#include "Explain.h"
#include "GameFingerprints.h"

namespace
{
    namespace c = cgdf::code;

    int g_failures = 0;
    int g_checks = 0;

    void Check(bool a_ok, const char* a_what)
    {
        ++g_checks;
        if (!a_ok) {
            ++g_failures;
            std::printf("    FAIL: %s\n", a_what);
        }
    }

    void Section(const char* a_name)
    {
        std::printf("[%s]\n", a_name);
    }

    bool Is(const c::Function& a_function, std::uint64_t a_id, std::size_t a_size, std::uint64_t a_hash)
    {
        return a_function.id == a_id && a_function.fingerprint.size == a_size && a_function.fingerprint.hash == a_hash;
    }

    std::uint64_t Hash(std::string_view a_text)
    {
        return c::Fnv1a64(reinterpret_cast<const std::uint8_t*>(a_text.data()), a_text.size());
    }

    void TestHash()
    {
        Section("FNV-1a 64 (published test vectors)");
        Check(Hash("") == 0xCBF29CE484222325, "empty input is the offset basis");
        Check(Hash("a") == 0xAF63DC4C8601EC8C, "\"a\"");
        Check(Hash("foobar") == 0x85944171F73967E8, "\"foobar\"");
    }

    void TestAE()
    {
        Section("AE 1.6.1170: exactly 1.0.1's values");
        const auto& ae = c::kAE;
        Check(ae.major == 1 && ae.minor == 6 && ae.patch == 1170, "version");
        Check(Is(ae.isGroupTarget, 44706, 0xA6, 0x3239568B6498E700), "check 44706");
        Check(Is(ae.lockForRead, 68233, 0x70, 0x9A7F003A00887109), "LockForRead 68233");
        Check(Is(ae.lockForWrite, 68234, 0x7E, 0x9B15381233F14F43), "LockForWrite 68234");
        Check(Is(ae.unlockForRead, 68239, 0x05, 0xB9FF0DCD992A3E6A), "UnlockForRead 68239");
        Check(Is(ae.unlockForWrite, 68240, 0x1A, 0x2A3217348DDE53B5), "UnlockForWrite 68240");
        Check(ae.getHandle == 37476, "handle helper 37476");
    }

    void TestSE()
    {
        Section("SE 1.5.97: as read by tools/probe");
        const auto& se = c::kSE;
        Check(se.major == 1 && se.minor == 5 && se.patch == 97, "version");
        Check(Is(se.isGroupTarget, 43484, 0xA6, 0x25F74E238D4EC1D6), "check 43484");
        Check(Is(se.lockForRead, 66976, 0x70, 0xB125F01BE41E1F6F), "LockForRead 66976");
        Check(Is(se.lockForWrite, 66977, 0x7E, 0x706888D3F12AF32D), "LockForWrite 66977");
        Check(Is(se.unlockForRead, 66982, 0x05, 0xB9FF0DCD992A3E6A), "UnlockForRead 66982");
        Check(Is(se.unlockForWrite, 66983, 0x1C, 0xFFCFB3AEE1CDC3AD), "UnlockForWrite 66983 (0x1C bytes)");
        Check(se.getHandle == 36477, "handle helper 36477");

        // What the probe showed, as relations between the two tables.
        Check(se.isGroupTarget.fingerprint.size == c::kAE.isGroupTarget.fingerprint.size, "the check is the same length on both");
        Check(se.isGroupTarget.fingerprint.hash != c::kAE.isGroupTarget.fingerprint.hash, "...but its call displacements differ");
        Check(se.unlockForRead.fingerprint.hash == c::kAE.unlockForRead.fingerprint.hash, "UnlockForRead is the same 5 bytes on both");
    }

    void TestAE17()
    {
        Section("AE 1.7.104: as read from the running game");
        const auto& ae17 = c::kAE17;
        Check(ae17.major == 1 && ae17.minor == 7 && ae17.patch == 104, "version");
        Check(Is(ae17.isGroupTarget, 44706, 0xA6, 0xCA0433EFBAF0A7B1), "check 44706");
        Check(Is(ae17.lockForRead, 68233, 0x70, 0xD5E21A50D9A54081), "LockForRead 68233");
        Check(Is(ae17.lockForWrite, 68234, 0x7E, 0x930339D0D28A73BF), "LockForWrite 68234");
        Check(Is(ae17.unlockForRead, 68239, 0x05, 0xB9FF0DCD992A3E6A), "UnlockForRead 68239");
        Check(Is(ae17.unlockForWrite, 68240, 0x1A, 0x2A3217348DDE53B5), "UnlockForWrite 68240");
        Check(ae17.getHandle == 37476, "handle helper 37476");

        // The same IDs and lengths as 1.6.1170; the unlocks are the same bytes.
        using Member = c::Function c::Runtime::*;
        const Member members[] = { &c::Runtime::isGroupTarget, &c::Runtime::lockForRead, &c::Runtime::lockForWrite,
                                   &c::Runtime::unlockForRead, &c::Runtime::unlockForWrite };
        for (const Member f : members) {
            Check((ae17.*f).id == (c::kAE.*f).id && (ae17.*f).fingerprint.size == (c::kAE.*f).fingerprint.size,
                  "same ID and length as 1.6.1170");
        }
        Check(ae17.unlockForRead.fingerprint.hash == c::kAE.unlockForRead.fingerprint.hash, "UnlockForRead is 1.6.1170's bytes");
        Check(ae17.unlockForWrite.fingerprint.hash == c::kAE.unlockForWrite.fingerprint.hash, "UnlockForWrite is 1.6.1170's bytes");
        Check(ae17.isGroupTarget.fingerprint.hash != c::kAE.isGroupTarget.fingerprint.hash, "the check's call displacements differ");
    }

    void TestAEGOG()
    {
        Section("GOG AE 1.6.1179: as read from its exe on disk");
        const auto& gog = c::kAEGOG;
        Check(gog.major == 1 && gog.minor == 6 && gog.patch == 1179, "version");
        Check(std::string_view(gog.name) == "AE 1.6.1179", "named AE 1.6.1179 in the log");
        Check(Is(gog.isGroupTarget, 44706, 0xA6, 0x8660E0FC6F34150C), "check 44706");
        Check(Is(gog.lockForRead, 68233, 0x70, 0x2D81215ED3E36681), "LockForRead 68233");
        Check(Is(gog.lockForWrite, 68234, 0x7E, 0x1C2BF3228F970C06), "LockForWrite 68234");
        Check(Is(gog.unlockForRead, 68239, 0x05, 0xB9FF0DCD992A3E6A), "UnlockForRead 68239");
        Check(Is(gog.unlockForWrite, 68240, 0x1A, 0x2A3217348DDE53B5), "UnlockForWrite 68240");
        Check(gog.getHandle == 37476, "handle helper 37476");

        // The same IDs and lengths as 1.6.1170; the unlocks are the same bytes; the rest moved.
        using Member = c::Function c::Runtime::*;
        const Member members[] = { &c::Runtime::isGroupTarget, &c::Runtime::lockForRead, &c::Runtime::lockForWrite,
                                   &c::Runtime::unlockForRead, &c::Runtime::unlockForWrite };
        for (const Member f : members) {
            Check((gog.*f).id == (c::kAE.*f).id && (gog.*f).fingerprint.size == (c::kAE.*f).fingerprint.size,
                  "same ID and length as 1.6.1170");
        }
        Check(gog.unlockForRead.fingerprint.hash == c::kAE.unlockForRead.fingerprint.hash, "UnlockForRead is 1.6.1170's bytes");
        Check(gog.unlockForWrite.fingerprint.hash == c::kAE.unlockForWrite.fingerprint.hash, "UnlockForWrite is 1.6.1170's bytes");
        Check(gog.isGroupTarget.fingerprint.hash != c::kAE.isGroupTarget.fingerprint.hash &&
                  gog.isGroupTarget.fingerprint.hash != c::kAE17.isGroupTarget.fingerprint.hash,
              "the check's call displacements differ from both Steam AE builds");
    }

    void TestAEGOG659()
    {
        Section("GOG AE 1.6.659: as read from its exe on disk (experimental build)");
        const auto& gog = c::kAEGOG659;
        Check(gog.major == 1 && gog.minor == 6 && gog.patch == 659, "version");
        Check(std::string_view(gog.name) == "AE 1.6.659", "named AE 1.6.659 in the log");
        Check(Is(gog.isGroupTarget, 44706, 0xA6, 0xE891E0CE6838FCAA), "check 44706");
        Check(Is(gog.lockForRead, 68233, 0x70, 0xC3DF32B449B6F0BD), "LockForRead 68233");
        Check(Is(gog.lockForWrite, 68234, 0x7E, 0x8F908E8865E0EE73), "LockForWrite 68234");
        Check(Is(gog.unlockForRead, 68239, 0x05, 0xB9FF0DCD992A3E6A), "UnlockForRead 68239");
        Check(Is(gog.unlockForWrite, 68240, 0x1A, 0x2A3217348DDE53B5), "UnlockForWrite 68240");
        Check(gog.getHandle == 37476, "handle helper 37476");

        using Member = c::Function c::Runtime::*;
        const Member members[] = { &c::Runtime::isGroupTarget, &c::Runtime::lockForRead, &c::Runtime::lockForWrite,
                                   &c::Runtime::unlockForRead, &c::Runtime::unlockForWrite };
        for (const Member f : members) {
            Check((gog.*f).id == (c::kAE.*f).id && (gog.*f).fingerprint.size == (c::kAE.*f).fingerprint.size,
                  "same ID and length as 1.6.1170");
        }
        Check(gog.unlockForRead.fingerprint.hash == c::kAE.unlockForRead.fingerprint.hash, "UnlockForRead is 1.6.1170's bytes");
        Check(gog.unlockForWrite.fingerprint.hash == c::kAE.unlockForWrite.fingerprint.hash, "UnlockForWrite is 1.6.1170's bytes");
        Check(gog.isGroupTarget.fingerprint.hash != c::kAEGOG.isGroupTarget.fingerprint.hash &&
                  gog.lockForRead.fingerprint.hash != c::kAEGOG.lockForRead.fingerprint.hash &&
                  gog.lockForWrite.fingerprint.hash != c::kAEGOG.lockForWrite.fingerprint.hash,
              "the check and the locks hash differently from 1.6.1179 (placed differently)");
    }

    void TestCallOffsets()
    {
        Section("call offsets lie inside the check");
        for (const auto* runtime : { &c::kAE, &c::kAEGOG, &c::kAEGOG659, &c::kAE17, &c::kSE }) {
            const auto size = runtime->isGroupTarget.fingerprint.size;
            Check(c::kIsGroupTargetCallLockForRead + 5 <= size, runtime->name);
            Check(c::kIsGroupTargetCallGetHandle + 5 <= size, runtime->name);
            Check(c::kIsGroupTargetCallUnlockForRead + 5 <= size, runtime->name);
            Check(c::kIsGroupTargetCallLockForRead < c::kIsGroupTargetCallGetHandle &&
                      c::kIsGroupTargetCallGetHandle < c::kIsGroupTargetCallUnlockForRead,
                  "lock, then handle, then unlock");
        }
    }

    void TestForGame()
    {
        Section("a table only for the five exact versions");
        Check(c::ForGame(1, 6, 1170) == &c::kAE, "1.6.1170 -> AE");
        Check(c::ForGame(1, 6, 1179) == &c::kAEGOG, "1.6.1179 -> GOG AE 1.6.1179");
        Check(c::ForGame(1, 6, 659) == &c::kAEGOG659, "1.6.659 -> GOG AE 1.6.659");
        Check(c::ForGame(1, 7, 104) == &c::kAE17, "1.7.104 -> AE 1.7.104");
        Check(c::ForGame(1, 5, 97) == &c::kSE, "1.5.97 -> SE");
        const std::uint16_t others[][3] = { { 1, 6, 640 }, { 1, 6, 1130 }, { 1, 6, 629 }, { 1, 5, 80 }, { 1, 5, 39 }, { 1, 4, 15 }, { 1, 7, 99 }, { 1, 7, 105 }, { 0, 0, 0 } };
        for (const auto& v : others) {
            char what[64];
            std::snprintf(what, sizeof(what), "%u.%u.%u -> none", v[0], v[1], v[2]);
            Check(c::ForGame(v[0], v[1], v[2]) == nullptr, what);
        }
        static_assert(c::ForGame(1, 6, 1170) == &c::kAE && c::ForGame(1, 6, 1179) == &c::kAEGOG && c::ForGame(1, 6, 659) == &c::kAEGOG659 && c::ForGame(1, 7, 104) == &c::kAE17 && c::ForGame(1, 5, 97) == &c::kSE && !c::ForGame(1, 6, 640));
    }

    void TestUnlockForWriteCondition()
    {
        Section("UnlockForWrite: SE's test equals AE's for every count");
        // AE: cmp count, 0x80000001.  SE: dec eax; cmp eax, 0x80000000.
        std::uint64_t differ = 0;
        std::uint32_t count = 0;
        do {
            const bool ae = count == 0x80000001u;
            const bool se = static_cast<std::uint32_t>(count - 1u) == 0x80000000u;
            differ += ae != se;
        } while (++count != 0);
        std::printf("    2^32 counts checked, %llu differ\n", static_cast<unsigned long long>(differ));
        Check(differ == 0, "same condition for all 2^32 counts");
    }
}

namespace
{
    void TestJumpDecoder()
    {
        Section("explaining a failed check: jump decoding (made-up bytes)");
        namespace d = cgdf::diag;
        constexpr std::uint64_t at = 0x140001000;

        static constexpr std::uint8_t e9fwd[] = { 0xE9, 0x10, 0x00, 0x00, 0x00 };
        Check(d::Decode(at, e9fwd, sizeof(e9fwd)).kind == d::JumpKind::kDirect && d::Decode(at, e9fwd, sizeof(e9fwd)).target == at + 5 + 0x10,
              "jmp rel32, forward");
        const std::uint8_t e9back[] = { 0xE9, 0xF0, 0xFF, 0xFF, 0xFF };
        Check(d::Decode(at, e9back, sizeof(e9back)).target == at + 5 - 0x10, "jmp rel32, backward");
        const std::uint8_t ebback[] = { 0xEB, 0xFE };
        Check(d::Decode(at, ebback, sizeof(ebback)).kind == d::JumpKind::kDirect && d::Decode(at, ebback, sizeof(ebback)).target == at,
              "jmp rel8 to itself");
        const std::uint8_t ff25[] = { 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11 };
        Check(d::Decode(at, ff25, sizeof(ff25)).kind == d::JumpKind::kIndirect && d::Decode(at, ff25, sizeof(ff25)).target == at + 6,
              "jmp [rip+0] (SKSE trampoline form): the slot right after it");
        const std::uint8_t movrax[] = { 0x48, 0xB8, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0xFF, 0xE0 };
        Check(d::Decode(at, movrax, sizeof(movrax)).kind == d::JumpKind::kDirect && d::Decode(at, movrax, sizeof(movrax)).target == 0x1122334455667788,
              "mov rax, imm64; jmp rax");
        const std::uint8_t movr11[] = { 0x49, 0xBB, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0x41, 0xFF, 0xE3 };
        Check(d::Decode(at, movr11, sizeof(movr11)).target == 0x1122334455667788, "mov r11, imm64; jmp r11");
        // The shape a player's log showed hooking SE UnlockForWrite (address made up).
        const std::uint8_t movrdx[] = { 0x48, 0xBA, 0x00, 0x00, 0x0D, 0xB2, 0x50, 0x01, 0x00, 0x00, 0xFF, 0xE2, 0x90, 0x90 };
        Check(d::Decode(at, movrdx, sizeof(movrdx)).kind == d::JumpKind::kDirect && d::Decode(at, movrdx, sizeof(movrdx)).target == 0x150B20D0000,
              "mov rdx, imm64; jmp rdx");
        const std::uint8_t movrcx[] = { 0x48, 0xB9, 1, 2, 3, 4, 5, 6, 7, 8, 0xFF, 0xE1 };
        Check(d::Decode(at, movrcx, sizeof(movrcx)).target == 0x0807060504030201, "mov rcx, imm64; jmp rcx");
        const std::uint8_t movr8[] = { 0x49, 0xB8, 1, 2, 3, 4, 5, 6, 7, 8, 0x41, 0xFF, 0xE0 };
        Check(d::Decode(at, movr8, sizeof(movr8)).kind == d::JumpKind::kDirect, "mov r8, imm64; jmp r8");
        const std::uint8_t movr15[] = { 0x49, 0xBF, 1, 2, 3, 4, 5, 6, 7, 8, 0x41, 0xFF, 0xE7 };
        Check(d::Decode(at, movr15, sizeof(movr15)).kind == d::JumpKind::kDirect, "mov r15, imm64; jmp r15");
        const std::uint8_t mismatched[] = { 0x48, 0xBA, 1, 2, 3, 4, 5, 6, 7, 8, 0xFF, 0xE0 };  // mov rdx, ...; jmp rax
        Check(d::Decode(at, mismatched, sizeof(mismatched)).kind == d::JumpKind::kNone, "mov rdx then jmp rax is not taken as a jump to the constant");
        const std::uint8_t r8jmprax[] = { 0x49, 0xB8, 1, 2, 3, 4, 5, 6, 7, 8, 0xFF, 0xE0, 0x90 };  // mov r8, ...; jmp rax
        Check(d::Decode(at, r8jmprax, sizeof(r8jmprax)).kind == d::JumpKind::kNone, "mov r8 then jmp rax is not either");

        // Ordinary code is not a jump.
        const std::uint8_t prologue[] = { 0x40, 0x57, 0x48, 0x83, 0xEC, 0x20 };          // push rdi; sub rsp, 0x20
        const std::uint8_t movrax_nojmp[] = { 0x48, 0xB8, 1, 2, 3, 4, 5, 6, 7, 8, 0xC3, 0x90 };  // mov rax, imm64; ret
        const std::uint8_t short_e9[] = { 0xE9, 0x10 };                                     // too short to read
        Check(d::Decode(at, prologue, sizeof(prologue)).kind == d::JumpKind::kNone, "a function prologue");
        Check(d::Decode(at, movrax_nojmp, sizeof(movrax_nojmp)).kind == d::JumpKind::kNone, "mov rax, imm64 without the jmp");
        Check(d::Decode(at, short_e9, sizeof(short_e9)).kind == d::JumpKind::kNone, "a truncated jmp");
        static_assert(cgdf::diag::Decode(0x1000, e9fwd, sizeof(e9fwd)).target == 0x1015);
    }
}

namespace
{
    // A function in this executable, for hooks to land in.
    __declspec(noinline) int HookTarget(int a_value)
    {
        return a_value * 3 + 1;
    }

    void TestExplain()
    {
        Section("explaining a failed check: following real jumps in memory (code built here)");
        namespace d = cgdf::diag;
        auto* page = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        const auto base = reinterpret_cast<std::uintptr_t>(page);
        const auto self = d::ModuleOf(reinterpret_cast<std::uintptr_t>(&HookTarget));
        const auto target = reinterpret_cast<std::uint64_t>(&HookTarget);
        const auto has = [](const std::string& a_text, const std::string& a_part) { return a_text.find(a_part) != std::string::npos; };
        std::printf("    this test is %s\n", self.c_str());

        // An SKSE-style hook: jmp rel32 to a trampoline, which does jmp [rip+0] to the hook.
        auto* tramp = page + 0x100;
        const std::uint8_t ff25[] = { 0xFF, 0x25, 0, 0, 0, 0 };
        std::memcpy(tramp, ff25, sizeof(ff25));
        std::memcpy(tramp + 6, &target, 8);
        auto* hooked = page;
        const std::int32_t rel = static_cast<std::int32_t>(tramp - (hooked + 5));
        hooked[0] = 0xE9;
        std::memcpy(hooked + 1, &rel, 4);
        std::memset(hooked + 5, 0xCC, 11);
        auto text = d::Explain(base, false);
        std::printf("    hooked through a trampoline: %s\n", text.c_str());
        Check(has(text, "hooked") && has(text, self), "names the DLL a trampolined hook lands in");

        // mov rax, imm64; jmp rax straight into the hook.
        auto* direct = page + 0x200;
        direct[0] = 0x48;
        direct[1] = 0xB8;
        std::memcpy(direct + 2, &target, 8);
        direct[10] = 0xFF;
        direct[11] = 0xE0;
        std::memset(direct + 12, 0xCC, 4);
        text = d::Explain(base + 0x200, false);
        Check(has(text, "hooked") && has(text, self), "names the DLL a mov/jmp hook lands in");

        // A call site rewritten to call the trampoline.
        auto* site = page + 0x300;
        const std::int32_t callRel = static_cast<std::int32_t>(tramp - (site + 5));
        site[0] = 0xE8;
        std::memcpy(site + 1, &callRel, 4);
        std::memset(site + 5, 0xCC, 11);
        text = d::Explain(base + 0x300, true);
        std::printf("    rewritten call site: %s\n", text.c_str());
        Check(has(text, self), "names the DLL a rewritten call site ends up in");

        // The player's shape: mov rdx, imm64; jmp rdx, straight into the hook.
        auto* viaRdx = page + 0x600;
        viaRdx[0] = 0x48;
        viaRdx[1] = 0xBA;
        std::memcpy(viaRdx + 2, &target, 8);
        viaRdx[10] = 0xFF;
        viaRdx[11] = 0xE2;
        std::memset(viaRdx + 12, 0x90, 4);
        text = d::Explain(base + 0x600, false);
        Check(has(text, "hooked") && has(text, self), "names the DLL a mov rdx/jmp rdx hook lands in");

        // A hook landing in code generated at runtime (outside any DLL): say so, and show how it starts.
        auto* stub = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        const std::uint8_t stubCode[] = { 0x48, 0x83, 0xEC, 0x28, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 };
        std::memcpy(stub, stubCode, sizeof(stubCode));
        const std::uint64_t stubAddress = reinterpret_cast<std::uint64_t>(stub);
        auto* toStub = page + 0x780;
        toStub[0] = 0x48;
        toStub[1] = 0xBA;
        std::memcpy(toStub + 2, &stubAddress, 8);
        toStub[10] = 0xFF;
        toStub[11] = 0xE2;
        std::memset(toStub + 12, 0x90, 4);
        text = d::Explain(base + 0x780, false);
        std::printf("    hook into runtime code: %s\n", text.c_str());
        Check(has(text, "code generated at runtime") && has(text, "48 83 EC 28"), "a hook into runtime-generated code says so and shows its first bytes");
        VirtualFree(stub, 0, MEM_RELEASE);

        // Not hooked: ordinary but different code.
        auto* differs = page + 0x400;
        const std::uint8_t code[] = { 0x8B, 0x41, 0x04, 0xFF, 0xC8, 0x3D, 0x01, 0x00, 0x00, 0x80, 0x75, 0x0B, 0x33, 0xC0, 0x89, 0x01 };
        std::memcpy(differs, code, sizeof(code));
        text = d::Explain(base + 0x400, false);
        std::printf("    different code: %s\n", text.c_str());
        Check(has(text, "isn't hooked") && has(text, "differs"), "says the code differs when there is no jump");

        // A jump to somewhere no module covers.
        auto* nowhere = page + 0x500;
        const std::uint64_t unmapped = 0x00007FF000000000;
        nowhere[0] = 0x48;
        nowhere[1] = 0xB8;
        std::memcpy(nowhere + 2, &unmapped, 8);
        nowhere[10] = 0xFF;
        nowhere[11] = 0xE0;
        text = d::Explain(base + 0x500, false);
        Check(!has(text, self) && !has(text, "isn't hooked"), "a jump into nothing is still reported as a change, naming no DLL");

        Check(d::Hex(base + 0x400, 4) == "8B 41 04 FF", "Hex prints bytes");
        Check(HookTarget(2) == 7, "the hook target is real code");
        VirtualFree(page, 0, MEM_RELEASE);
    }
}

int main()
{
    std::printf("Per-runtime tables (src/GameFingerprints.h): IDs, lengths and hashes only, no game code\n\n");
    TestHash();
    TestAE();
    TestAEGOG();
    TestAEGOG659();
    TestAE17();
    TestSE();
    TestCallOffsets();
    TestForGame();
    TestUnlockForWriteCondition();
    TestJumpDecoder();
    TestExplain();
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
