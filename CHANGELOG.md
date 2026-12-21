# Changelog

## 1.2.2 - GOG 1.6.659 Experimental (2026-12-21)

- Experimental build: also runs on GOG Skyrim AE 1.6.659.

## 1.2.1 (2026-12-19)

- Supports the GOG release of Skyrim AE (1.6.1179).

## 1.2.0 (2026-12-16)

**Skyrim AE 1.7.104 support**, from the same DLL. 1.6.1170 and 1.5.97 behaviour is unchanged.

- **The same code on 1.7.104.** 1.7.104 uses 1.6.1170's Address Library IDs. Its code was read from the running 1.7.104 game and compared with 1.6.1170's, read from a running 1.6.1170 game, with every call and data target named by its Address Library ID. These are instruction for instruction the same:
  - the replaced check 44706, with the same offsets (`+0x160`, `+0x08`, `+0x18`, `0xA8`) and its calls at `+0x2E`, `+0x3C`, `+0x8C`;
  - the four lock functions (68233, 68234, 68239, 68240) and the handle helper 37476;
  - both sides of the deadlock: starting combat (38561, 33228, 44704, 37759, 39515) and the AI update's knowledge walk (39578, 27293, 37533, 37534, 38571), plus 28722.
- The 1.7.104 table: the lock functions hash the same as on 1.6.1170 except LockForRead and LockForWrite, whose imported-call displacements moved; the check hashes differently because its three call displacements did. The log-only probe (0.4.0) found the same values in the game.
- **Loads on 1.6.1170, 1.7.104 and 1.5.97 only.** The AE loader's version data lists 1.6.1170 and 1.7.104. Every install check stays.
- The zip carries the third-party notices (`CombatGroupDeadlockFix-THIRD_PARTY_NOTICES.txt`): CommonLibSSE-NG, and spdlog, DirectXTK and DirectXMath through it.
- The log names the runtime: `installed at SkyrimSE+818C50 (ID 44706, AE 1.7.104)`.
- `tests/runtimetest` checks the 1.7.104 table and that 1.7.99 and 1.7.105 get none.
- Release builds go through neutral paths (`scripts/neutral-paths.ps1`), with Visual Studio 2022, from an empty build folder, using only packages already installed, and `scripts/package.ps1` refuses a DLL with a local path in it.

**Also new since the 1.1.0 upload** (written after it, first shipped here):

- **When an install check fails, the log now says why**, so a report needs no follow-up. Each failed check gets one line naming the cause:
  - "it has been hooked: it now jumps into SomeMod.dll": another plugin hooked that function. The plugin follows the hook through any trampoline to the DLL it lands in. Recognised forms: `jmp rel32`, `jmp rel8`, `jmp [rip+d]`, and `mov <any register>, imm64; jmp <that register>`.
  - "it has been hooked: it now jumps to …, code generated at runtime outside any DLL, which starts …": the hook leads into code a hooking library generated at runtime; its first bytes show where it goes next.
  - "it isn't hooked, but the code itself differs: a different or modified SkyrimSE.exe?": no hook, different code.
  
  A second line gives what was found: the hash and the first 16 bytes, or the call site's bytes. The final line now says the fix is inactive and the game is unchanged and safe to play. Behaviour is unchanged: on any mismatch nothing is patched.
- Every launch logs the game executable's identity (`PE timestamp`, `image size`), so two players' logs can be compared.
- Added `tests/runtimetest` (84 checks with the 1.7.104 table):
  - the AE table is exactly 1.0.1's;
  - the SE table holds the probe's values;
  - only 1.6.1170, 1.7.104 and 1.5.97 get a table;
  - SE's `UnlockForWrite` condition equals AE's for every count;
  - the hook decoder reads every jump form it knows;
  - the explanations, run on hooks built in memory, name the right DLL.
  
  No game code is in the tests.
**Tested in game on 1.7.104:** it installs at `SkyrimSE+818C50`, and play showed no issues. The freeze itself hasn't been seen to happen there yet.

## 1.1.0 (released on Nexus)

**Skyrim SE 1.5.97 support**, from the same DLL. AE 1.6.1170 behaviour is unchanged.

- **The same freeze exists on 1.5.97.** It was found in the running game with a log-only probe (`tools/probe`) and compared with AE's, instruction by instruction, in the same probe's AE run (which re-found every AE value and passed its self-check):
  - the replaced check is ID 43484 there, the same code as AE's 44706, with the same combat group offsets;
  - the lock functions behave the same (SE's `UnlockForWrite` is encoded 2 bytes longer, with the same result);
  - both sides of the deadlock are there, on the same locks: starting combat holds the group's write lock while it write-locks an actor's AI data, and that actor's update holds the AI data's read lock while it asks the check.
- **Loads on 1.6.1170 and 1.5.97 only**, each with its own table of IDs and code fingerprints. The SE loader's query accepts 1.5.97 only; the AE loader's version data still lists 1.6.1170 only. Every install check stays: the exact version, the fingerprints of the check and the four lock functions, and the check's three calls. On any mismatch nothing is patched.
- The log names the runtime: `installed at SkyrimSE+76A5E0 (ID 43484, SE 1.5.97)` on SE, `installed at SkyrimSE+803DF0 (ID 44706, AE 1.6.1170)` on AE.
- The CommonLib build now includes SE (`--skyrim_se=y --skyrim_ae=y`).

## 1.0.1 (2026-10-11)

Licence and source only; the code is unchanged.

- Relicensed to GPL-3.0-or-later with the Modding Exception, the terms of CommonLibSSE-NG v7, which the plugin is built with. Earlier releases said MIT by mistake.
- The source is public: https://github.com/kezc7/CombatGroupDeadlockFix
- The download includes the licence (`CombatGroupDeadlockFix-LICENSE.txt`) and the exceptions (`CombatGroupDeadlockFix-EXCEPTIONS.md`).

## 1.0.0 (2026-10-11)

First public release. It replaces ID 44706 with the same check, done the same way, except that it stops waiting for a combat group's lock after 500 ms.

It was audited against the 1.6.1170 code before release (see [docs/TECHNICAL.md](docs/TECHNICAL.md)); the changes from the private development build ("1.0" in the docs) were:

**Fixes**
- **Fast-fail no longer answers "not a target" when no writer holds the lock.** 1.0's fast-fail mode counted a lost race with another *reader* as a failure. For 2 s after any give-up, that thread could get false answers about the group while only readers were around: 14–48% of tries in the lock test. The read-lock now retries reader races at once, as the game's `LockForRead` does, and only waits on a writer.
- **Quick give-ups are limited to the hold that caused them.** 1.0 reused a give-up for 2 s, keyed only on the lock's address. That covered any later short write by any thread, and any new group at the same address, and those answers were never logged. Now a quick give-up needs all of these:
  - the same writer still holds the lock;
  - the thread is still asking back to back, with no pause of 50 ms or more;
  - less than 2 s since the full wait.
  
  Taking the lock forgets the give-up.
- **Only loads on Skyrim AE 1.6.1170.** 1.0 declared Address Library version independence, so SKSE would load it on any AE runtime, including 1.7.x. It now declares 1.6.1170 as its only compatible runtime, and checks again before anything else.
- **Verifies everything it depends on before patching.** 1.0 checked about 30 of the 166 bytes of ID 44706. 1.1 checks:
  - all 166 bytes of 44706;
  - all of the game's four lock functions (LockForRead, LockForWrite, UnlockForRead, UnlockForWrite), because the replacement shares their protocol;
  - the targets of 44706's three calls.
  
  Each failed check is logged by name.
- **Returns 0 or 1 in all of `eax`,** as the game's function does. 1.0 returned a C++ `bool`, which only defines `al`. All callers that can be found test `al`, but some are virtual calls.

**Other changes**
- Waits of 100 ms or more that still get the lock are logged (rate-limited), to show how close normal play comes to the 500 ms limit.
- Logging is rate-limited to the first 20 of each kind, then every 100th, and never happens while the combat group's lock is held.
- The DLL carries a version resource (1.0.0); the development build's read 0.0.0.
- Added `tests/locktest`, which runs the bounded read-lock against a model of the game's lock.
- Install checks compare length and FNV-1a 64 fingerprints of the game's code (`src/GameFingerprints.h`), not copies of it; no game code is in the repository or the DLL.
- The packaging script always builds release, runs the lock test, and refuses a stale DLL.

## Before release

- **Development build (2026-10-09, "1.0" in the docs):** the first version, not published.
