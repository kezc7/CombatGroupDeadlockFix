// Combat Group Deadlock Fix (Skyrim AE 1.6.1170, GOG AE 1.6.1179, AE 1.7.104 and SE 1.5.97, SKSE).
// This build also runs on GOG AE 1.6.659: an experimental variant, labelled as such in its log.
//
// A vanilla engine deadlock, traced in the author's game on 2026-10-09 (a debugger
// snapshot of the frozen process, then the code read from the running game):
//
//   Thread A starts combat (Actor::StartCombat, ID 38561). It takes the game's
//   global combat lock and a combat group's lock (CombatGroup + 0x160) for
//   WRITING, then (IDs 33228 -> 44704 -> 37759 -> 39515) wants to add an entry
//   to another actor's knowledge list, which needs that actor's AI-data lock
//   (MiddleHighProcessData + 0x238) for WRITING.
//
//   Thread B updates that same actor (ID 39578). It holds the actor's AI-data
//   lock for READING while it walks the knowledge list looking for a hostile
//   actor (27293), and for each entry asks whether it is hostile (37534 ->
//   38571), part of which is "is this actor one of that combat group's
//   targets?" -- ID 44706, which wants the combat group's lock for READING.
//
//   Each waits for the lock the other holds; the game's lock never gives up,
//   and the main thread waits on both: the game freezes.
//
// The fix: ID 44706 is replaced by the same check, done the same way (the
// group's lock for reading, the actor's handle, a scan of the group's target
// list, then the lock released), except that it doesn't wait forever for the
// group's lock. If a writer holds it for more than half a second -- in normal
// play writers hold it for far less -- it gives up and answers "not a target"
// for that one check. Thread B can then finish, let go of the actor's lock,
// and thread A carries on. While the same writer still holds the lock, the
// same thread then gives up at once (thread B asks once per knowledge entry),
// so the hitch stays short. Nothing else in the game is changed. GameLock.h
// has the lock; docs/TECHNICAL.md has the evidence.
//
// 1.1.0 (2026-10-17): SE 1.5.97 as well, from the same DLL. The same deadlock
// is there, read from the running SE game with tools/probe and checked against
// AE's in the same probe: thread A is StartCombat 37608 -> 32481 -> 43482,
// which holds the group's write lock (+0x160) while 43563 -> 36743 -> 38505
// write-locks the actor's AI-data lock ([process + 0x10] + 0x238); thread B
// is 38560, which calls 27995 to walk the knowledge list under that lock's
// read side, ending in 43484 -- 44706's twin, instruction for instruction,
// with the same offsets. GameFingerprints.h has both runtimes' tables.
//
// 1.2.0 (2026-12-15): AE 1.7.104 as well. Its code was read from the running
// 1.7.104 game and compared with 1.6.1170's, also read from a running game:
// the check, the lock functions and both sides of the deadlock are the same
// code, with the same IDs and offsets; only call and data displacements moved.
//
// 1.2.1 (2026-12-19): GOG AE 1.6.1179 as well. Its SkyrimSE.exe has no Steam
// wrapper, so its code was read from disk: the check and the lock functions
// are 1.6.1170's code with the same IDs and offsets, only placed differently
// (GameFingerprints.h). It gets its own table and is handled like 1.6.1170.
//
// 1.2.2 GOG 1.6.659 Experimental (2026-12-21): GOG AE 1.6.659 as well, in a
// separate build. Its code was read from disk the same way: the check, the
// lock functions and both sides of the deadlock are 1.6.1170's code with the
// same IDs and offsets (GameFingerprints.h). Its own table, handled like
// 1.6.1170.

#include "pch.h"

#include <atomic>
#include <cstring>
#include <format>
#include <string>

#include "Explain.h"
#include "GameFingerprints.h"
#include "GameLock.h"

namespace
{
    constexpr std::string_view kName = "CombatGroupDeadlockFix";
    constexpr REL::Version kVersion{ 1, 2, 2, 0 };
    constexpr std::string_view kVariant = "GOG 1.6.659 Experimental";
    // GOG 1.6.1179 as GOG's SKSE reports and compares it: 1.6.1179.1 (010649B1), the last part being
    // its runtime type (1 = GOG). CommonLib's SKSE::RUNTIME_1_6_1179 is 1.6.1179.0, which it never
    // reports. The Address Library file follows the exe's own version, 1.6.1179.0, as usual.
    constexpr REL::Version kAEGOG{ 1, 6, 1179, 1 };
    // GOG 1.6.659, the same way: GOG's SKSE 2.2.3 is expected to report it as 1.6.659.1 (01062931).
    constexpr REL::Version kAEGOG659{ 1, 6, 659, 1 };
    constexpr REL::Version kAE17{ 1, 7, 104, 0 };  // not in CommonLib's SKSE/Version.h

    // Half a second: far beyond any write hold in normal play (a hold that
    // long is already a visible hitch), short enough that the deadlock costs
    // a hitch instead of a freeze. After a give-up, the same thread gives up
    // at once while the same writer holds the lock and the thread keeps
    // asking (no pause of 50 ms: about three ticks of GetTickCount64, far
    // longer than the gap between two asks of one knowledge walk), for at
    // most 2 s; then it waits in full again. See LockGroupForRead.
    constexpr cgdf::GroupLockPolicy kPolicy{ .giveUpAfterMs = 500, .quickAnswerForMs = 2000, .quickGapMs = 50 };
    // Waits this long that still got the lock are logged, to show how close
    // normal play comes to the give-up time.
    constexpr std::uint64_t kSlowWaitMs = 100;

    using GetHandleFn = std::uint32_t* (*)(RE::TESObjectREFR*, std::uint32_t*);
    GetHandleFn g_getHandle = nullptr;  // AE 37476 / SE 36477, as the check calls it

    std::atomic<std::uint32_t> g_giveUps{ 0 };
    std::atomic<std::uint32_t> g_quickGiveUps{ 0 };
    std::atomic<std::uint32_t> g_slowWaits{ 0 };

    // The first few of each, then every 100th, so a bad case can't flood the log.
    bool ShouldLog(std::uint32_t a_count)
    {
        return a_count <= 20 || a_count % 100 == 0;
    }

    // AE 44706 / SE 43484, (CombatGroup*, actor) -> is the actor in the
    // group's target list. Same reads as the game's: the lock at +0x160, the targets' data at
    // +0x08 and count at +0x18, 0xA8 bytes each, handle first. Returns 0 or 1
    // in all of eax, as the game's does (movzx eax, dil).
    std::uint32_t IsGroupTarget(std::uint8_t* a_group, RE::TESObjectREFR* a_actor)
    {
        auto* lock = reinterpret_cast<cgdf::GameLock*>(a_group + 0x160);
        const auto lockResult = cgdf::LockGroupForRead(lock, kPolicy);
        if (lockResult.outcome == cgdf::GroupLock::kQuickGaveUp) {
            ++g_quickGiveUps;
            return 0;
        }
        if (lockResult.outcome == cgdf::GroupLock::kGaveUp) {
            const auto count = ++g_giveUps;
            if (ShouldLog(count)) {
                SKSE::log::warn("gave up after {} ms waiting for a combat group's lock (written by thread {}); "
                                "answered 'not a target' so the deadlock can clear (give-up #{}, {} quick give-ups so far)",
                                lockResult.waitedMs, static_cast<std::uint32_t>(lockResult.writer), count, g_quickGiveUps.load());
            }
            return 0;
        }

        std::uint32_t handle = 0;
        const std::uint32_t wanted = *g_getHandle(a_actor, &handle);
        bool found = false;
        const auto total = *reinterpret_cast<const std::uint32_t*>(a_group + 0x18);
        if (total != 0) {
            const auto targets = *reinterpret_cast<const std::uint8_t* const*>(a_group + 0x08);
            for (std::uint32_t i = 0; i < total; ++i) {
                if (*reinterpret_cast<const std::uint32_t*>(targets + static_cast<std::size_t>(i) * 0xA8) == wanted) {
                    found = true;
                    break;
                }
            }
        }
        cgdf::UnlockForRead(lock);

        if (lockResult.waitedMs >= kSlowWaitMs) {
            const auto count = ++g_slowWaits;
            if (ShouldLog(count)) {
                SKSE::log::info("waited {} ms for a combat group's lock, then got it (slow wait #{})", lockResult.waitedMs, count);
            }
        }
        return found ? 1 : 0;
    }

    bool CallsTo(std::uintptr_t a_site, std::uintptr_t a_target)
    {
        if (*reinterpret_cast<const std::uint8_t*>(a_site) != 0xE8) {
            return false;
        }
        std::int32_t rel = 0;
        std::memcpy(&rel, reinterpret_cast<const void*>(a_site + 1), sizeof(rel));
        return a_site + 5 + rel == a_target;
    }

    void Install(const cgdf::code::Runtime& a_runtime)
    {
        const auto at = [](std::uint64_t a_id) { return REL::Relocation<std::uintptr_t>{ REL::ID(a_id) }.address(); };
        const auto function = at(a_runtime.isGroupTarget.id);
        const auto lockForRead = at(a_runtime.lockForRead.id);
        const auto lockForWrite = at(a_runtime.lockForWrite.id);
        const auto unlockForRead = at(a_runtime.unlockForRead.id);
        const auto unlockForWrite = at(a_runtime.unlockForWrite.id);
        const auto getHandle = at(a_runtime.getHandle);

        // All of the check, and all four lock functions whose protocol the
        // replacement has to share, must be exactly as verified for this
        // runtime: their fingerprints (length and hash) must match.
        struct Check
        {
            std::string                     what;
            bool                            ok;
            std::uintptr_t                  address;      // the function, or the call site
            const cgdf::code::Fingerprint*  fingerprint;  // null for a call site
        };
        const auto named = [](std::string_view a_what, std::uint64_t a_id) { return std::format("{} (ID {})", a_what, a_id); };
        const auto function_ = [&](std::string_view a_what, const cgdf::code::Function& a_function, std::uintptr_t a_address) {
            return Check{ named(a_what, a_function.id), cgdf::code::Matches(a_address, a_function.fingerprint), a_address, &a_function.fingerprint };
        };
        const auto call = [&](std::string a_what, std::size_t a_offset, std::uintptr_t a_target) {
            return Check{ std::move(a_what), CallsTo(function + a_offset, a_target), function + a_offset, nullptr };
        };
        const Check checks[] = {
            function_("combat group check", a_runtime.isGroupTarget, function),
            call("its call to LockForRead", cgdf::code::kIsGroupTargetCallLockForRead, lockForRead),
            call(named("its call to the handle function", a_runtime.getHandle), cgdf::code::kIsGroupTargetCallGetHandle, getHandle),
            call("its call to UnlockForRead", cgdf::code::kIsGroupTargetCallUnlockForRead, unlockForRead),
            function_("LockForRead", a_runtime.lockForRead, lockForRead),
            function_("LockForWrite", a_runtime.lockForWrite, lockForWrite),
            function_("UnlockForRead", a_runtime.unlockForRead, unlockForRead),
            function_("UnlockForWrite", a_runtime.unlockForWrite, unlockForWrite),
        };
        bool ok = true;
        for (const auto& check : checks) {
            if (check.ok) {
                continue;
            }
            ok = false;
            // The first line says why; the second has what was found, for a report.
            SKSE::log::error("the game's {} isn't the original {} code: {}", check.what, a_runtime.name, cgdf::diag::Explain(check.address, check.fingerprint == nullptr));
            if (check.fingerprint) {
                const auto size = check.fingerprint->size;
                SKSE::log::error("    found {:X} bytes hashing to {:016X} (expected {:016X}); they start {}",
                                 size, cgdf::code::Fnv1a64(reinterpret_cast<const std::uint8_t*>(check.address), size),
                                 check.fingerprint->hash, cgdf::diag::Hex(check.address, (std::min)(size, std::size_t{ 16 })));
            } else {
                SKSE::log::error("    found {} at SkyrimSE+{:X}", cgdf::diag::Hex(check.address, 5), check.address - REL::Module::get().base());
            }
        }
        if (!ok) {
            SKSE::log::error("not installed: this fix is inactive, and the game has been left unchanged and is safe to play "
                             "(see \"Log\" in the readme or on the mod page)");
            return;
        }

        g_getHandle = reinterpret_cast<GetHandleFn>(getHandle);
        SKSE::AllocTrampoline(14);
        SKSE::GetTrampoline().write_branch<5>(function, &IsGroupTarget);
        SKSE::log::info("installed at SkyrimSE+{:X} (ID {}, {}): a combat group's lock is waited for {} ms at most",
                        function - REL::Module::get().base(), a_runtime.isGroupTarget.id, a_runtime.name, kPolicy.giveUpAfterMs);
    }
}

namespace
{
    constexpr SKSE::PluginVersionData MakePluginVersionData()
    {
        SKSE::PluginVersionData version{};
        version.PluginVersion(kVersion);
        version.PluginName(kName);
        version.AuthorName("KezC7");
        // The AE loader reads this: only the AE runtimes this was verified on.
        // (The SE loader asks SKSEPlugin_Query instead.)
        version.CompatibleVersions({ SKSE::RUNTIME_SSE_1_6_1170, kAEGOG, kAEGOG659, kAE17 });
        version.UsesNoStructs();
        return version;
    }
}

SKSE_PLUGIN_VERSION = MakePluginVersionData();

// Only the SE and VR loaders call this (the AE loader reads
// SKSEPlugin_Version): accept SE 1.5.97, decline everything else.
SKSE_EXPORT bool SKSEPlugin_Query(const SKSE::QueryInterface* a_skse, SKSE::PluginInfo* a_info)
{
    a_info->infoVersion = SKSE::PluginInfo::kVersion;
    a_info->name = kName.data();
    a_info->version = kVersion.pack();
    return !a_skse->IsEditor() && a_skse->RuntimeVersion() == SKSE::RUNTIME_SSE_1_5_97;
}

extern "C" __declspec(dllexport) bool SKSEAPI SKSEPlugin_Load(const SKSE::LoadInterface* a_skse)
{
    // Only the runtimes this was verified on, exactly -- checked before
    // SKSE::Init, which would load the Address Library for whatever runtime
    // this is. (SKSE's own log records the plugin as not loaded.)
    const auto runtime = a_skse->RuntimeVersion();
    if (runtime != SKSE::RUNTIME_SSE_1_6_1170 && runtime != kAEGOG && runtime != kAEGOG659 && runtime != kAE17 &&
        runtime != SKSE::RUNTIME_SSE_1_5_97) {
        return false;
    }
    const auto* table = cgdf::code::ForGame(runtime.major(), runtime.minor(), runtime.patch());
    if (!table) {
        return false;
    }
    REL::Module::reset();
    SKSE::Init(a_skse);  // logs the name and version
    {
        // Which executable this is, so two players' logs can be compared:
        // the PE header's timestamp and image size differ between builds.
        const auto base = REL::Module::get().base();
        const auto nt = base + *reinterpret_cast<const std::uint32_t*>(base + 0x3C);
        SKSE::log::info("{} build, on Skyrim {} (SkyrimSE.exe: PE timestamp {:08X}, image size {:X})", kVariant, runtime.string("."),
                        *reinterpret_cast<const std::uint32_t*>(nt + 8), *reinterpret_cast<const std::uint32_t*>(nt + 24 + 56));
    }
    Install(*table);
    return true;
}
