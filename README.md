# Combat Group Deadlock Fix 1.2.2 - GOG 1.6.659 Experimental

An SKSE plugin for **Skyrim AE 1.6.1170, AE 1.6.1179 (GOG), AE 1.7.104 and SE 1.5.97** (one DLL) that fixes a vanilla engine freeze (a deadlock) that can happen as a fight breaks out. This build also runs on **GOG AE 1.6.659**.

**This build is experimental.** I made it for a GOG install downgraded to 1.6.659, for testing. On every other version it does exactly what 1.2.1 does; if you aren't on GOG 1.6.659, use 1.2.1. It is built for GOG 1.6.659 with SKSE 2.2.3 for GOG and Address Library for SKSE Plugins (the All in One / AE file, which has `versionlib-1-6-659-0.bin`). I checked the replaced function, the game's lock functions and both sides of the freeze against the 1.6.659 `SkyrimSE.exe` on disk: the same code as 1.6.1170 and 1.6.1179, only placed differently ([docs/TECHNICAL.md](docs/TECHNICAL.md#gog-ae-16659-experimental-build)). I haven't run it in a game yet. Please send back `skse64.log` and `CombatGroupDeadlockFix.log` from `Documents\My Games\Skyrim Special Edition GOG\SKSE\`.

**Status: new.** The lock code and the replaced function have been verified against the 1.6.1170 code, and the lock is tested against a model of the game's lock. The freeze was traced in a real game; reports of the fix stepping in are welcome.

**SE 1.5.97 (from 1.1.0, an optional file on Nexus):** The same deadlock and the same replaced function (ID 43484 there) were found in the running 1.5.97 game with a log-only probe and compared with AE's instruction by instruction; see [docs/TECHNICAL.md](docs/TECHNICAL.md#se-1597). See [docs/TECHNICAL.md](docs/TECHNICAL.md#in-game-test-plan).

**AE 1.7.104 (from 1.2.0):** installed and played without issues; the freeze itself hasn't been seen there yet. 1.7.104 uses 1.6.1170's Address Library IDs. The replaced function, the game's lock functions and both sides of the deadlock were read from the running 1.7.104 game and compared with 1.6.1170's, also read from a running game: the same code, instruction for instruction. See [docs/TECHNICAL.md](docs/TECHNICAL.md#ae-17104).

**GOG AE 1.6.1179 (from 1.2.1):** not yet played. 1.6.1179 uses 1.6.1170's Address Library IDs for everything this fix touches. The GOG exe has no Steam wrapper, so its code was read from disk: the replaced function and the game's lock functions are 1.6.1170's code, only placed differently. See [docs/TECHNICAL.md](docs/TECHNICAL.md#gog-ae-161179).

## The freeze

Starting combat locks a combat group for writing, then waits for another actor's AI data. That actor's update holds its AI data while it looks for hostile actors. For each candidate, it asks whether that actor is a target of the same combat group (Address Library ID 44706 on AE 1.6.1170, 1.6.1179 and 1.7.104, 43484 on SE), which needs the group's lock. Each side waits for the other forever.

## The fix

That check is replaced by the same check, made the same way, with one difference: it stops waiting for the group's lock after half a second and answers "not a target" for that check.
- While the same stuck writer still holds the lock, the same thread answers at once, so the rest of the update doesn't wait again.
- In normal play the lock is held for far less than half a second, so the check behaves as before.
- Before patching, the plugin fingerprints the check and the game's lock functions for the running version. If anything differs, it changes nothing.

## Requirements

- Skyrim **1.6.1170**, **1.6.1179** (GOG), **1.7.104** or **1.5.97** exactly, or **1.6.659** (GOG) with this experimental build (not 1.6.640, 1.6.1130, other 1.7 builds or VR)
- [SKSE64](https://skse.silverlock.org/) for your version
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444) for your version (AE or SE)

## Build

```
git submodule update --init --recursive
xmake f -P . -y -p windows -a x64 -m release --skyrim_se=y --skyrim_ae=y --skyrim_vr=n
xmake build CombatGroupDeadlockFix
xmake build locktest && xmake run locktest
xmake build runtimetest && xmake run runtimetest
```

Release: `pwsh -File scripts\package.ps1` (PowerShell 7) builds through neutral paths, runs both tests and zips the mod into `dist/`. It refuses to start if a locked package isn't installed, so it never downloads.

The SE and 1.7.104 values were read with a separate log-only probe plugin; its sources aren't in this repository.

## Documents

- [docs/TECHNICAL.md](docs/TECHNICAL.md): the deadlock, the game's lock as verified, the replacement, risks, alternatives and the test plan
- [CHANGELOG.md](CHANGELOG.md)

## Licence

GPL-3.0-or-later with the Modding Exception: see [LICENSE](LICENSE) and [EXCEPTIONS.md](EXCEPTIONS.md). These are the same terms as [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG), which Combat Group Deadlock Fix is built with. Source: https://github.com/kezc7/CombatGroupDeadlockFix

The DLL is built with CommonLibSSE-NG 7.0.0 and, through it, spdlog, DirectXTK and DirectXMath (MIT). Their notices are in `THIRD_PARTY_NOTICES.txt`.
