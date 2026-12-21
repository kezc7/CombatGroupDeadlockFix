# Combat Group Deadlock Fix: technical notes

> Version names: "1.0" and "1.1" (two parts) in this document are development builds: the private build of 2026-10-09 and the audited code, released publicly as **1.0.0**. Release numbers have three parts: 1.0.0, 1.0.1, **1.1.0**, which adds SE 1.5.97, **1.2.0**, which adds AE 1.7.104, and **1.2.1**, which adds GOG AE 1.6.1179. **1.2.2 - GOG 1.6.659 Experimental** is a separate, unreleased build that adds GOG AE 1.6.659.

Skyrim AE **1.6.1170**, from 1.1.0 SE **1.5.97**, from 1.2.0 AE **1.7.104**, and from 1.2.1 GOG AE **1.6.1179**, from one DLL; the experimental 1.2.2 build also GOG AE **1.6.659**. Nothing else. Every number written as an ID is an Address Library ID for its runtime; RVAs are offsets from the start of the executable. Sections before [SE 1.5.97](#se-1597) use AE IDs.

## How this was established

Everything below comes from the 1.6.1170 machine code, not from names or comments.
- The executable's code section is encrypted on disk (SteamStub). For the 1.0.0 audit it was decrypted locally, for reading only, and the result was confirmed by every function disassembling into clean, `int3`-padded code. That is no longer done: from 1.1.0, game code is read only from inside the running game, by `tools/probe` (see [SE 1.5.97](#se-1597)). Its AE self-check re-read every AE value used here from the running 1.6.1170 game and matched all of them (15 checks, PASS).
- The result matches, byte for byte, every pattern 1.0 had read from the running game on 2026-10-09.
- IDs were resolved with the Address Library database `versionlib-1-6-1170-0.bin`. Imports were resolved through the executable's import table: `175063` is `KERNEL32!GetCurrentThreadId`, and `175091` is `KERNEL32!Sleep`.
- The code the plugin depends on is fingerprinted in [`src/GameFingerprints.h`](../src/GameFingerprints.h): each function's length and FNV-1a 64 hash. Install hashes the live game and patches only on a match. None of those ranges contain base relocations, so the fingerprints are the same wherever the game loads. No game code is included.

## The deadlock

The deadlock was first seen in a debugger snapshot of a frozen game (2026-10-09). Every call edge below has since been confirmed in the 1.6.1170 code as a direct call or tail jump.

**Thread A starts combat.**
- `38561` (StartCombat) → `33228` → `44704` → `37759` → `39515`.
- Thread A holds the combat group's lock (`CombatGroup + 0x160`) for **writing**.
- `44704` also read-locks the same group, nested under the write.
- `39515` then calls `LockForWrite` (`68234`) on the other actor's AI-data lock (`+0x238`) to add a knowledge entry.

**Thread B updates that actor.**
- `39578` calls `LockForRead` (`68233`) on the same AI-data lock (`+0x238`).
- It then loops over the actor's knowledge entries (16-byte entries at `+0x220`), calling `27293` for each one. It stops at the first hostile actor it finds, then unlocks.
- `27293` → `37533` → `37534` ("is this actor hostile to that one") → `38571` (that actor's combat group, then `44706`).
- `44706` calls `LockForRead` on the group's lock.

Thread A waits for B's read lock to go, and B waits for A's write lock to go. Neither lock function has a timeout, so the game hangs.

## The game's `BSReadWriteLock` (verified)

| | |
|---|---|
| Layout | `+0 writerThread` (u32), `+4 count` (u32); 8 bytes. Matches CommonLibSSE-NG `RE::BSReadWriteLock`. |
| `count` | `0x80000000` while written, plus 1 per hold. A writer's first hold makes `0x80000001`; its nested reads and writes add to that. Otherwise it is the number of readers. |
| `LockForRead` (`68233`) | If `writerThread == GetCurrentThreadId()`: `lock inc count` (nested). Otherwise loop: `expected = count & 0x0FFFFFFF`, `lock cmpxchg count, expected+1`. A failed swap that saw a value `>= 0` retries at once (another reader moved the count). One that saw a value `< 0` (writer bit) calls `Sleep(0)` for 10,000 tries, then `Sleep(1)`, re-reads and retries. |
| `LockForWrite` (`68234`) | If already the writer: `lock inc count`. Otherwise loop `lock cmpxchg count, 0x80000001` expecting **0**, sleeping as above. Then `writerThread = tid; mfence`. |
| `UnlockForRead` (`68239`) | `lock dec count`, in every state. Nothing else. |
| `UnlockForWrite` (`68240`) | If `count == 0x80000001`: `writerThread = 0; mfence; xchg count, 0`. Otherwise `lock dec count`. |

Consequences:
- **The mask:** `0x0FFFFFFF` is exactly what `LockForRead` uses. A reader gets in only when bits 28..31 are all clear, so never while a writer holds the lock.
- **No pending-writer state:** a writer is only ever "in" (bit set, after a successful swap from 0) or "out". Readers can therefore always get in ahead of a waiting writer and can starve it. That is the game's design; this plugin neither adds to it nor removes it.
- **Recursion:** readers may nest (the count just rises; `44704` relies on this). The writer may take nested reads and writes.
- **Ordering:** every change to `count` is a lock-prefixed instruction, which is a full barrier on x64. Data read under the lock can't move outside it.
- **Transient states:** `writerThread` is set after the writer bit and cleared before it. For a moment, a written lock can show `writerThread == 0`.
- **Counter edges:** at `0x0FFFFFFF` readers, `LockForRead` makes `0x10000000`, and any later reader then spins forever. That needs 2^28 holds, so it is unreachable in practice.

## ID 44706 (verified)

The full function (`0xA6` bytes):
1. `lea rbx,[rcx+0x160]`; then `LockForRead`.
2. The actor's handle, via `37476(actor, &out)`. This returns `&out` and writes the invalid handle for a null or unreferenced actor.
3. A scan of `count = [group+0x18]` entries, each `0xA8` bytes, from `[group+0x08]`, comparing each entry's first dword to the handle.
4. `UnlockForRead`.
5. `movzx eax, dil`: it returns 0 or 1 in all of `eax`.

This matches CommonLibSSE-NG:
- `CombatGroup::targets` is a `BSTArray<CombatTarget>` at `+0x08`, so its data is at `+0x08` and its size at `+0x18`.
- `sizeof(CombatTarget) == 0xA8`, with `targetHandle` at `+0x00`.
- `CombatGroup::lock` is at `+0x160`.

Like the game's function, the replacement doesn't check for a null group. `38571` checks before calling.

**Callers.**
- 11 direct calls: `37766, 38626, 40590, 41240, 41260, 41261, 44704, 44711, 44756, 46876, 46888`.
- 2 tail jumps: `38560` (a virtual function in two vtables) and `38571`.
- `38571` itself has 21 callers.
- All 32 sites that can be found statically test only `al`. The callers of the virtual `38560` can't be listed statically. The replacement returns 0/1 in all of `eax`, as the game's does, so how a caller reads it doesn't matter.
- `44704` already holds a read lock on the same group when it calls `44706`. While any read is held no writer can get in, so that call can never time out.

## The replacement

`44706` is replaced in full: `write_branch<5>` at its first byte jumps to `IsGroupTarget` ([`src/main.cpp`](../src/main.cpp)). That function does the same five steps, in the same order, with the same reads.

The lock is taken by `LockForReadWithin` ([`src/GameLock.h`](../src/GameLock.h)). It follows `LockForRead` step for step: the nested path, the same mask and swap, an immediate retry when another reader moved the count, and `Sleep(0)`×10000 then `Sleep(1)` while a writer holds it. It differs in two places only:
1. **Waiting for a writer stops after a time limit.** On a give-up the function returns 0 ("not a target") without touching the lock.
2. A count with bits 28..30 set and bit 31 clear is treated as a writer, so the wait ends at the limit. The game would spin forever on it, but its code never makes that state.

Unlocking is `lock dec count`, the whole of `UnlockForRead`.

`tests/locktest` (below) shows that it leaves the lock word exactly as the modelled game lock does, in every state tested.

### The give-up policy

`LockGroupForRead` applies the policy: `giveUpAfterMs = 500`, `quickAnswerForMs = 2000`, `quickGapMs = 50`.

**500 ms wait.**
- In the deadlock, the write hold never ends, so the wait length is the hitch.
- Outside it, a write hold of 500 ms is already a visible stall. In the traced paths, a writer holds the group lock only while it does bounded work.
- Shorter waits make a false "not a target" during a legitimate long hold more likely (for example, a preempted writer or a loading spike). Longer waits lengthen the hitch.
- 500 ms is a judgement, not a measurement. Waits of 100 ms or more that do get the lock are logged, so in-game logs can show how close normal play comes to the limit.

**Quick give-ups.**
- After one full give-up, thread B is usually still in its knowledge walk. It still holds the AI-data lock, and it will ask again, up to twice per entry, about the same group. A full wait per entry would turn a 0.5 s hitch into several seconds.
- So the same thread gives up at once on the same lock while all of these hold:
  - the lock is still written by the same thread;
  - this thread has asked again within 50 ms of its last give-up. A walk asks back to back, and 50 ms is about three `GetTickCount64` ticks.
  - less than 2 s have passed since the full wait.
- A quick give-up still tries the lock once, so a lock that has come free is taken.
- Taking the lock forgets the give-up. Asks about other groups (the walk visits many actors) leave it alone.
- A thread id alone can't tell two holds by the same thread apart. Within the gap, a new hold by the same writer could still get a quick answer; the pause rule is what ends the reuse.

**Changes from 1.0.**
- In 1.0, the fast-fail state was the lock address plus 2 s. Its fast-fail mode also counted a lost race with another *reader* as a failure. With only readers around, it answered "not a target" on 14–48% of tries in `locktest`.
- Its state also applied to any later short hold, by any writer, and to a new group allocated at the same address. Those answers were never logged.

## What a "not a target" answer can do

The answer is "not a target" (0) only when the group's lock was write-held without a break for the full wait, or during a quick give-up as described above.

- **On the deadlock path:** `37534` treats "is a target of that actor's combat group" as *hostile* (`+0x195`). With 0, it falls through to its other checks (faction relations and so on). It may still find the actor hostile, or it may not. `27293` then doesn't pick that actor in this walk; it keeps looking or finds nothing.
  - That is the result of one search. It doesn't write AI state itself, and the next update searches again.
  - What `39578` does with "found nobody" this once was not traced further.
- **Elsewhere:** 44706 has 33 or more consumers. Most were not traced to their effects. Any of them gets 0 only after a 500 ms or longer write hold, which in vanilla would have been a 500 ms or longer stall of that thread.
  - It can't be ruled out that a single 0 there changes some persistent state. Examples would be a target-selection or combat-music decision, or a choice not to join or keep fighting.
  - This is the main behavioural risk. It needs in-game validation; see the test plan.
- **Diagnosis:** every full give-up is logged (the first 20, then every 100th), with the writing thread's id and a running count of quick give-ups. A give-up means a write hold of 500 ms or more. That is most likely this deadlock, but the log can't prove it.

## Alternatives considered

| Approach | Verdict |
|---|---|
| Fix the lock order: thread A takes the AI-data lock before the group lock | Needs `StartCombat`'s locking rewritten across `38561`/`33228`/`44704`. The global combat lock is also involved. Large, invasive, and needs the full lock graph. **Rejected.** |
| Thread A: try the AI-data write lock in `39515` and skip on failure | Skipping drops a knowledge entry, which is persistent state. Worse than a transient query answer. **Rejected.** |
| Thread A: defer the knowledge write until the group lock is released | Needs a queue, its own lifetime handling for the actors involved, and a guarantee that nothing reads the entry in the meantime. **Rejected** as too risky without a full model. |
| Thread B: release the AI-data read lock around the hostility check | The walk iterates a container that lock protects. Releasing it mid-walk risks iterating a changed container: a memory-safety risk. **Rejected.** |
| Only hook the `38571` call sites in `37534` | Narrower, so other callers keep vanilla behaviour. But any other reader that holds an AI-data lock and calls `44706` would still deadlock, and the hooks would sit at three call sites instead of one entry point. **Not chosen.** The global replacement only behaves differently after a 500 ms write hold. |
| **Bounded read-lock in `44706` (kept)** | Breaks the cycle on the side whose output is one transient query. Leaves every lock state as the game's lock would. Fingerprint-checked at install. |

## SE 1.5.97

The same deadlock exists in 1.5.97, and the replaced function is the same. Both were found in the running game with `tools/probe`, a log-only plugin (it patches nothing), run on both runtimes on 2026-10-17. Its AE run re-found every AE value above and passed its self-check (15 checks). Its dumps were disassembled offline and compared side by side, with call targets and RIP-relative addresses normalised.

**The replaced function and what it depends on**

| | AE 1.6.1170 | SE 1.5.97 | Compared |
|---|---|---|---|
| The check | `44706` (RVA `0x803DF0`) | `43484` (`0x76A5E0`) | Same instructions (0 differ); found from `IsCombatTarget` and, separately, by its shape |
| Length, FNV-1a 64 | `0xA6`, `3239568B6498E700` | `0xA6`, `25F74E238D4EC1D6` | Only the call displacements differ |
| Group lock, targets data, count, stride, handle | `+0x160`, `+0x08`, `+0x18`, `0xA8`, `+0` | the same | Read from the instructions |
| Calls: LockForRead, handle, UnlockForRead | `+0x2E`, `+0x3C`, `+0x8C` | the same | |
| Return | `movzx eax, dil` | the same | |
| Handle helper | `37476` | `36477` | 0 differ |
| `Actor::IsCombatTarget` (tail-jumps to the check) | `38571` | `37618` | 0 differ (CommonLib's pair confirmed) |
| `LockForRead` | `68233`, `0x70` | `66976`, `0x70` | 0 differ; imports `GetCurrentThreadId` at `+0x9`, `Sleep` at `+0x4D` on both |
| `LockForWrite` | `68234`, `0x7E` | `66977`, `0x7E` | 0 differ; same imports at `+0xD`, `+0x55` |
| `UnlockForRead` | `68239`, `0x05` | `66982`, `0x05` | The same 5 bytes |
| `UnlockForWrite` | `68240`, `0x1A` | `66983`, **`0x1C`** | See below |
| Callers of the check | 11 calls, 2 tail jumps | 10 calls, 2 tail jumps | All callers found test `al` |

**Every difference found:**
- **`UnlockForWrite`:** AE tests `count == 0x80000001` (`cmp eax, 0x80000001`); SE tests `count - 1 == 0x80000000` (`dec eax; cmp eax, 0x80000000`), so it is 2 bytes longer. That is the same condition for every 32-bit count (`tests/runtimetest` checks all 2^32), and both branches are otherwise identical. The lock behaves the same.
- **Call displacements and RIP-relative addresses** differ throughout, as the functions sit at different addresses. That is why every SE fingerprint except `UnlockForRead`'s differs from AE's.
- **Actor fields are 8 bytes lower on SE** in the code around the deadlock: `+0xC8 → +0xC0` and `+0xE8 → +0xE0` in the walk's per-entry function, and the actor's process at `+0xF8 → +0xF0`. This is the pre-1.6.629 layout change. None of these is used by the replacement; its offsets are inside `CombatGroup`, which is the same.
- **Some functions are split differently.** AE inlines the knowledge walk in `39578` and the write-locked tail in `44704`; SE calls helpers for both (below).
- **No absolute addresses** appear in the fingerprinted SE ranges (every operand is RIP-relative or an immediate), so no base relocation touches them and the fingerprints hold wherever the game loads.

**The deadlock on SE**

| | AE 1.6.1170 | SE 1.5.97 |
|---|---|---|
| Thread A: `StartCombat` | `38561` → `33228` (`+0x42F`) | `37608` → `32481` (`+0x434`) |
| Read-locks the group (`+0x160`), calls the check, then write-locks the group | `44704` (`+0x53`, `+0x5F`, `+0xBB`) | `43482` (`+0x40`, `+0x4C`, `+0xA8`) |
| While holding the group's write lock | `+0x2E5` → `37759` | `+0xDF` → `43563` → `36743` |
| Write-locks the actor's AI-data lock | `39515`: `mov rcx,[r14+0x10]; add rcx,0x238; call LockForWrite` | `38505`: `mov rcx,[rbp+0x10]; add rcx,0x238; call LockForWrite` |
| Thread B: holds that lock's read side over the knowledge walk | `39578` (inline: `lea rbx,[rax+0x238]`) | `38560` → `27995` (through the accessor `38604`: `mov rax,[rcx+0x10]; add rax,0x238`, the same as AE's `39635`) |
| Knowledge list | `[process+0x10]+0x220` | the same (accessor `38605`, as AE's `39636`) |
| Per entry | `27293` → `37533` → `37534` → `38571` → **`44706`** | `26620` → `36533` → `36534` → `37618` → **`43484`** |

`37759`/`36743` and `39515`/`38505` are the same code with different register allocation: each takes the actor's process and write-locks `[process+0x10]+0x238`. `38560` is identified as `39578`'s twin by its callers, which pair one for one with `39578`'s (`39108`/`38150`, `39110`/`38152`, `39209`/`38249`, `39637`/`38606`, with similar sizes). It builds the same per-entry functor as `39578` before calling `27995`.

One thing is inferred, not read: the probe's window of `38560` doesn't include where it sets the register it passes to `27995`. That it is the actor's process follows from `39578`, which uses that register the same way, and from `27995` using it only as `[x+0x10]+0x238` and `+0x220`, the process data's lock and list.

The plugin picks the table for the running game ([`src/GameFingerprints.h`](../src/GameFingerprints.h)). Everything else, including the replacement and the give-up policy, is shared.

## AE 1.7.104

1.7.104 uses 1.6.1170's Address Library IDs (Address Library format 5). On 2026-12-15 both games' decrypted code was copied from the running processes (read-only), and each function was disassembled from both copies with every call and data target replaced by the Address Library ID it falls in. In the 1.6.1170 copy, the first 5 bytes of `44706` were this fix's own hook; with them restored the function hashes to the 1.6.1170 table's value (`3239568B6498E700`), so the comparison is of the original code.

| ID | Length | 1.6.1170 vs 1.7.104 |
|---|---|---|
| `44706` (the check) | `0xA6` | Same instructions. RVA `0x818C50` on 1.7.104. FNV-1a 64 `CA0433EFBAF0A7B1` (call displacements moved). Calls at `+0x2E`, `+0x3C`, `+0x8C` reach `68233`, `37476`, `68239` |
| `68233` `LockForRead` | `0x70` | Same instructions; `D5E21A50D9A54081` (its `GetCurrentThreadId` and `Sleep` imports moved) |
| `68234` `LockForWrite` | `0x7E` | Same instructions; `930339D0D28A73BF` (imports moved) |
| `68239` `UnlockForRead` | `0x05` | The same bytes |
| `68240` `UnlockForWrite` | `0x1A` | The same bytes |
| `37476` (handle helper) | `0x3C` | Same instructions |
| Thread A: `38561`, `33228`, `44704`, `37759`, `39515` | | Same instructions |
| Thread B: `39578`, `27293`, `37533`, `37534`, `38571` | | Same instructions |
| `28722` (the walk's other caller) | | Same instructions |

The log-only probe (0.4.0, a separate plugin whose sources aren't in this repository) ran in the 1.7.104 game the same morning. It found the check by its callers and by its shape, the group lock at `+0x160`, the AI-data lock at `+0x238`, the reader `44704` and the write path `37759 → 39515`, and the same hashes as above. 13 of its 15 "1.7.104 vs 1.6.1170" lines said "same"; the two that differ are the check's hash and the lock hashes, which differ only where a call target moved.

## GOG AE 1.6.1179

The GOG release's `SkyrimSE.exe` (1.6.1179) has no Steam wrapper, so on 2026-12-19 its code was read from the file on disk, with IDs from Address Library's `versionlib-1-6-1179-0.bin`. That bin is not a superset of 1.6.1170's, but every ID this fix uses is in it: `44706`, `68233`, `68234`, `68239`, `68240`, `37476`. Each function's 1179 bytes were then rebuilt as 1.6.1170's by pointing every rel32 call and RIP-relative operand back at the same target's 1.6.1170 address (by Address Library ID; the two imports, `175063` `GetCurrentThreadId` and `175091` `Sleep`, by name). All five rebuilt functions hash to the 1.6.1170 table's values, so they are 1.6.1170's code, only placed differently.

| ID | Length | 1.6.1179 as it is (FNV-1a 64) | Rebuilt as 1.6.1170 |
|---|---|---|---|
| `44706` (the check) | `0xA6` | `8660E0FC6F34150C`; RVA `0x806020`. Calls at `+0x2E`, `+0x3C`, `+0x8C` reach `68233`, `37476`, `68239` | `3239568B6498E700` (= 1.6.1170) |
| `68233` `LockForRead` | `0x70` | `2D81215ED3E36681` (imports moved) | `9A7F003A00887109` (= 1.6.1170) |
| `68234` `LockForWrite` | `0x7E` | `1C2BF3228F970C06` (imports moved) | `9B15381233F14F43` (= 1.6.1170) |
| `68239` `UnlockForRead` | `0x05` | `B9FF0DCD992A3E6A`, the same bytes | the same |
| `68240` `UnlockForWrite` | `0x1A` | `2A3217348DDE53B5`, the same bytes | the same |

The two sides of the deadlock (thread A and thread B above) were not compared on 1.6.1179: the 1.6.1170 exe on disk is encrypted, so there is no 1.6.1170 copy to compare them with offline. 1.6.1179 is a later build of the same 1.6 line, and the check it calls is 1.6.1170's, so the deadlock is expected there; it hasn't been seen there.

GOG's SKSE reports this runtime as `1.6.1179.1` (packed `010649B1`; its own log says `2.2.6 010649B1`), so that is the value the version data declares and `SKSEPlugin_Load` checks. The Address Library file is picked from the exe's own version, `1.6.1179.0` (`versionlib-1-6-1179-0.bin`). The log's first line says `on Skyrim 1.6.1179.1`.

## GOG AE 1.6.659 (experimental build)

1.2.2 - GOG 1.6.659 Experimental is a separate build for a GOG install downgraded to 1.6.659 (`SkyrimSE.exe` file version 1.6.659.0, SHA-256 `ed933efcf099e5bbe3c3bc812f9ca67717c991a92badf34c3d6f6037f7693c9e`, PE timestamp `6333D7E7`, image size `3761000`). It has no Steam wrapper either, so on 2026-12-21 its code was read from disk, with IDs from Address Library v13's `versionlib-1-6-659-0.bin` (416,102 entries, not a superset of 1.6.1170's). Every ID this fix uses is in it: `44706` (`0x7A99E0`), `68233`, `68234`, `68239`, `68240`, `37476`.

Each function's 1.6.659 bytes were compared two ways: pointed back at 1.6.1170's addresses as for 1.6.1179 (calls and data by Address Library ID, `GetCurrentThreadId` and `Sleep` by import name), and pointed at 1.6.1179's addresses and compared with the 1.6.1179 exe's own bytes.

| ID | Length | 1.6.659 as it is (FNV-1a 64) | Rebuilt as 1.6.1170 | Against 1.6.1179 |
|---|---|---|---|---|
| `44706` (the check) | `0xA6` | `E891E0CE6838FCAA`; RVA `0x7A99E0`. Calls at `+0x2E`, `+0x3C`, `+0x8C` reach `68233`, `37476`, `68239` | `3239568B6498E700` (= 1.6.1170) | the same bytes |
| `68233` `LockForRead` | `0x70` | `C3DF32B449B6F0BD` (imports moved) | `9A7F003A00887109` (= 1.6.1170) | the same bytes |
| `68234` `LockForWrite` | `0x7E` | `8F908E8865E0EE73` (imports moved) | `9B15381233F14F43` (= 1.6.1170) | the same bytes |
| `68239` `UnlockForRead` | `0x05` | `B9FF0DCD992A3E6A`, the same bytes | the same | the same bytes |
| `68240` `UnlockForWrite` | `0x1A` | `2A3217348DDE53B5`, the same bytes | the same | the same bytes |

Unlike on 1.6.1179, both sides of the deadlock could be compared, because the 1.6.1179 exe is readable too: the handle helper `37476` and `44704`, `39515`, `39578`, `37534`, `37533`, `38571`, `27293`, `37759`, `33228`, `38561` and `28722` are each 1.6.1179's whole function, byte for byte once pointed at the same targets. The one difference is in `39578`, which loads a float constant from ID `188633` on 1.6.659 and `470032` on 1.6.1179; both hold 30.0. So the deadlock is expected on 1.6.659 as on 1.6.1170. It hasn't been seen there, and this build hasn't been run there.

GOG's SKSE for 1.6.659 is the 2.2.3 GOG build. By the 1.6.1179 rule (the runtime type, 1, in the last part), it is expected to report `1.6.659.1`, packed `01062931`, and that is what the version data declares and `SKSEPlugin_Load` checks. That build of SKSE hasn't been read here: if it reports another value, the AE loader won't load this plugin, and `skse64.log` says so. The Address Library file follows the exe's own version, `1.6.659.0`. The log line after SKSE's says `GOG 1.6.659 Experimental build, on Skyrim 1.6.659.1 (SkyrimSE.exe: PE timestamp 6333D7E7, image size 3761000)`, then `installed at SkyrimSE+7A99E0 (ID 44706, AE 1.6.659)`.

CommonLib on 1.6.659: minor version 6 makes it the AE runtime, so it loads `versionlib-1-6-659-0.bin` (format 2); the 1.7.99-gated relocations are off. `SKSE::Init`, `write_branch` and `PluginVersionData` use no ID.

## Install checks

All of these must pass, or nothing is patched and each failed check is logged:
- The plugin loads only on 1.6.1170, 1.6.1179, 1.7.104 and 1.5.97, and in the experimental 1.2.2 build on 1.6.659 (declared as `1.6.659.1`, packed `01062931`). The AE loader reads `SKSEPlugin_Version`, which declares 1.6.1170, 1.6.1179 and 1.7.104 as its compatible runtimes (1.6.1179 as `1.6.1179.1`, packed `010649B1`: GOG's SKSE puts its runtime type, 1, in the last part and compares the packed value exactly), with no Address Library version independence. The SE loader asks `SKSEPlugin_Query`, which accepts only 1.5.97 (and not the editor). `SKSEPlugin_Load` checks the runtime again, exactly, before anything else, and picks that runtime's table.
- The check's fingerprint (all `0xA6` bytes) matches: `44706` on AE (each build's own hash), `43484` on SE.
- Its three calls go to that runtime's `LockForRead`, handle helper and `UnlockForRead`.
- The fingerprints of all four lock functions match. The replacement shares their protocol, so if another mod changed any of them, the plugin must not install.

When a check fails, the log says why ([`src/Explain.h`](../src/Explain.h)), so a player's first report is enough:
- **Function hooked:** if the function now starts with a jump (`jmp rel32`, `jmp rel8`, `jmp [rip+d]`, or `mov <any register>, imm64; jmp <that register>`), the plugin follows it through up to four hops, trampolines included, and names the DLL it lands in. If the hook leads into code generated at runtime outside any DLL, the log says so and shows its first 16 bytes.
  - The first SE report this produced was a `mov rdx, imm64; jmp rdx` hook on `UnlockForWrite` (`66983`), leading into runtime-generated code. 1.1.0's first decoder didn't know that form and reported "the code itself differs"; it is decoded now.
- **Call site rewritten:** a call site that now calls somewhere else is followed the same way.
- **Code differs, no hook:** the log says "the code itself differs", which points to a different or modified `SkyrimSE.exe`.
- **Bytes for a report:** a second line gives the hash and first 16 bytes found, or a call site's 5 bytes. This goes only to the player's own log; nothing is stored in the repository or the DLL.
- **Executable identity:** every launch logs `SkyrimSE.exe`'s PE timestamp and image size, so logs from two players can be compared.

Nothing is written to saves. Another plugin that patches `44706` after this one will see a `jmp`, and its own checks decide what it does.

## Tests

### `tests/locktest.cpp`: simulation, not the game

This runs the bounded reader against a C++ model of the game's lock, written from the behaviour above (the same on both runtimes). No game code is used. It runs:
- the same lock word as the modelled game lock, single-threaded: free, 5 readers, `0x0FFFFFFE` and `0x0FFFFFFF` readers, written by this thread, nested twice;
- uncontended and nested (read under own write);
- 12 simultaneous readers, mixing the game's and ours;
- a game writer holding the lock: the give-up timing, a one-try quick answer, the lock word untouched, and recovery;
- a writer that lets go mid-wait;
- a game writer waiting for our read;
- the policy:
  - quick give-ups while the same writer holds the lock;
  - a new hold waited for again;
  - a different writer waited for in full;
  - a pause ending the reuse;
  - the 2 s cap;
  - other groups in between not resetting it;
- reader races with no wait allowed: 300,000 tries, compared with 1.0's algorithm;
- the impossible count;
- 3 s of stress: 3 game writers (with nested reads through ours), 3 game readers and 4 bounded readers with 0–3 ms limits, checking mutual exclusion and untorn data.

```
xmake build locktest
xmake run locktest
```

It shows that the bounded reader and the modelled lock agree. It does **not** show anything about how the game uses these locks, or that the deadlock is fixed.

### `tests/runtimetest.cpp`: the per-runtime tables

IDs, lengths and hashes only; no game code. It checks:
- FNV-1a 64 against its published test vectors;
- the AE table is exactly 1.0.1's (so AE behaviour is unchanged);
- the SE table holds the probe's values;
- the call offsets lie inside the check, in order;
- a table is picked for 1.6.1170, 1.6.1179, 1.6.659 (experimental build), 1.7.104 and 1.5.97 only (not 1.6.640, 1.6.629, 1.6.1130, 1.5.80, 1.5.39, VR 1.4.15, 1.7.99 or 1.7.105);
- the 1.7.104 table holds the values in [AE 1.7.104](#ae-17104);
- the 1.6.1179 table holds the values in [GOG AE 1.6.1179](#gog-ae-161179), with 1.6.1170's IDs and lengths;
- the 1.6.659 table holds the values in [GOG AE 1.6.659](#gog-ae-16659-experimental-build), with 1.6.1170's IDs and lengths;
- SE's `UnlockForWrite` condition equals AE's for all 2^32 counts;
- the hook decoder reads every jump form above, from made-up bytes;
- the explanations, run on hooks and code the test builds in its own memory (an SKSE-style trampoline, `mov rax; jmp rax`, `mov rdx; jmp rdx`, a hook into runtime-generated code, a rewritten call site, plain different code, a jump to unmapped memory), name the right DLL, describe the runtime code, or say the code differs.

```
xmake build runtimetest
xmake run runtimetest
```

### In-game test plan

Use 1.6.1170, 1.6.1179 (GOG), 1.7.104 or 1.5.97 with SKSE and Address Library. On 1.6.1179, 1.7.104 and 1.5.97 every step matters more: they have had far less play. Keep `CombatGroupDeadlockFix.log` from each session.

1. **Install check.** Load a save. The log shows `installed at SkyrimSE+803DF0 (ID 44706, AE 1.6.1170)` on 1.6.1170, `installed at SkyrimSE+806020 (ID 44706, AE 1.6.1179)` on GOG 1.6.1179, `installed at SkyrimSE+7A99E0 (ID 44706, AE 1.6.659)` on GOG 1.6.659 (experimental build), `installed at SkyrimSE+818C50 (ID 44706, AE 1.7.104)` on 1.7.104, or `installed at SkyrimSE+76A5E0 (ID 43484, SE 1.5.97)` on SE, and no errors. Repeat with the plugin removed, and with it on a different runtime: SKSE's own log should show it isn't loaded there.
2. **Large battles.** Run 20 or more NPCs against each other: Whiterun or Solitude civil war sieges, a giant camp with followers, or summoned armies. Run 10 or more battles.
3. **Followers.** Use 3 or more followers (if a follower framework allows it), entering and leaving combat repeatedly.
4. **Combat start and end.** Aggro and flee repeatedly; yield, use calm effects, and fight in stealth (detection changes).
5. **Target switching.** Use a mixed-faction fight (Forsworn, Silver Hand and guards) where targets keep changing; use frenzy effects.
6. **Death in combat.** Kill group members mid-fight, kill the last target, and kill an actor while it is joining a fight.
7. **Cell transitions.** Leave and enter interiors mid-fight; fast travel during combat (where allowed); followers crossing load doors.
8. **Long sessions.** Play 3 or more hours with frequent combat. Watch for freezes, and for NPCs who stop fighting, stand idle while hostile, or won't re-engage.
9. **AI mods.** Repeat 2, 4 and 5 with the combat AI mods in use (for example, mods that change combat styles or detection), and with other SKSE freeze fixes installed.
10. **Read the log afterwards.**
    - Count the give-ups.
    - For each give-up, note whether a freeze would have been expected and whether combat carried on normally.
    - Check the slow-wait lines. Waits approaching 500 ms in normal play would argue for raising the limit.

Please report any give-up followed by broken combat behaviour, any freeze with the plugin installed, or slow waits near the limit, with the log.

## Build

```
git submodule update --init --recursive
xmake f -P . -y -p windows -a x64 -m release --skyrim_se=y --skyrim_ae=y --skyrim_vr=n
pwsh -File scripts\package.ps1
```

`package.ps1` does the following:
- builds through neutral paths (`scripts/neutral-paths.ps1`), so the DLL and PDB hold no local folder names;
- refuses to start if a package locked in `xmake-requires.lock` isn't installed, so it never downloads;
- configures release, builds the plugin, `locktest` and `runtimetest`, and runs both tests;
- refuses a DLL older than the sources, or one whose file version doesn't match `xmake.lua`;
- writes `dist/CombatGroupDeadlockFix-<version>.zip` (with the licence and the third-party notices) and checks the DLL inside it for local paths.

## Verification status

| Kind | What |
|---|---|
| Source review | All of `src/` and `tests/`, plus the CommonLib parts used (`SKSE::Init`, `Trampoline::write_branch`, `PluginVersionData`). |
| Static (GOG 1.6.1179, from disk) | The check and the four lock functions, rebuilt as 1.6.1170's ([GOG AE 1.6.1179](#gog-ae-161179)). |
| Static (GOG 1.6.659, from disk) | The check, the four lock functions, the handle helper and both sides of the deadlock, against 1.6.1170's hashes and 1.6.1179's bytes ([GOG AE 1.6.659](#gog-ae-16659-experimental-build)). Experimental build only. |
| Static (AE, 1.0.0 audit) | Lock functions, the check, its callers and the deadlock chain, from the decrypted 1.6.1170 code (no longer done). |
| Probe (log-only, in game) | AE 1.6.1170: every value used here, self-check PASS (15 checks). SE 1.5.97: the tables and the deadlock chain in [SE 1.5.97](#se-1597). |
| Built DLL | Exports `SKSEPlugin_Version`, `SKSEPlugin_Query`, `SKSEPlugin_Load`; version block: `versionIndependence = 0`, compatible runtimes 1.6.1170, 1.6.1179.1 (GOG) and 1.7.104 (SE 1.5.97 is accepted through `SKSEPlugin_Query`). The compiled replacement does the same memory operations, calls and returns as 1.0.1's. |
| Unit tests | `locktest` 61 checks (lock model, both runtimes' behaviour); `runtimetest` 105 checks (1.2.1, with the 1.6.1179 table). All passing. |
| Debugger | The freeze snapshot that found the deadlock (AE, 2026-10-09). |
| In game | 1.0.x on 1.6.1170. 1.1.0 on 1.5.97: released as an optional file on 2026-10-17. 1.2.0 on 1.7.104 (2026-12-15): `installed at SkyrimSE+818C50`, played without issues; the freeze itself hasn't been seen there yet. |
