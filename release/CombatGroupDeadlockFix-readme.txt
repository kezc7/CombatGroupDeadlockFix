Combat Group Deadlock Fix 1.2.2 - GOG 1.6.659 Experimental
Skyrim AE 1.6.1170, AE 1.6.1179 (GOG), AE 1.7.104 and SE 1.5.97, and in this
build GOG AE 1.6.659 (one DLL for all five) - needs
SKSE64 and Address Library for SKSE Plugins for your game version

THIS BUILD IS EXPERIMENTAL
I made it for a GOG install downgraded to 1.6.659, for testing. On every other
version it does exactly what 1.2.1 does; if you aren't on GOG 1.6.659, use
1.2.1 instead.
- Built for GOG Skyrim 1.6.659 with SKSE 2.2.3 for GOG and Address Library
  for SKSE Plugins (the All in One / AE file, with versionlib-1-6-659-0.bin).
- I checked the code it replaces and the code it relies on against the
  1.6.659 SkyrimSE.exe: the same code as 1.6.1170 and 1.6.1179, only placed
  differently. I haven't run it in a game yet.
- Please send back skse64.log and CombatGroupDeadlockFix.log, both in
  Documents\My Games\Skyrim Special Edition GOG\SKSE\.

Fixes a freeze in the vanilla engine (a deadlock) that can happen as a fight
breaks out.

THE FREEZE
When combat starts, the game locks that fight's "combat group" (the list of
who is fighting whom). It then waits to update another NPC's knowledge of the
fight.

At the same moment, that NPC's own AI update holds its knowledge list while it
looks for enemies. For each one it asks the same combat group "is this person
one of your targets?".

Each side waits for the lock the other holds. The game's locks never give up,
so the game freezes.

THE FIX
That one "is this one of your targets?" check is replaced by the same check,
done the same way, with one difference: if it can't get the combat group's
lock within half a second, it gives up and answers "not a target" for that
check.
- While the same stuck lock remains, that AI update gets the same answer at
  once, so the hitch stays short.
- In normal play the lock is held for a tiny fraction of a second, so nothing
  changes.
- In the freeze, both sides can carry on. The worst case is a hitch of about
  half a second instead of a hard freeze.

What "not a target" can do: in that moment, one NPC may not count someone as
an enemy, so it may not react to them. The next AI update asks again. This
only happens after the lock has been held for half a second, which in the
unmodified game would have been a freeze or a long stall.

SAFETY
- It only loads on Skyrim 1.6.1170, 1.6.1179 (GOG), 1.7.104 and 1.5.97 (and
  GOG 1.6.659 in this build), and uses the code it
  checked for the one you run.
- Before changing anything, it fingerprints all of the game code it relies
  on. If anything differs (another game version, or another mod changed the
  same code), it leaves the game alone and says why in its log.
- Nothing is written to your save, so it can be added or removed at any time.

INSTALL
Install with your mod manager. Or copy SKSE\Plugins\CombatGroupDeadlockFix.dll
into Skyrim's Data\SKSE\Plugins folder. Remove it the same way.

LOG
Documents\My Games\Skyrim Special Edition\SKSE\CombatGroupDeadlockFix.log
(on GOG: Documents\My Games\Skyrim Special Edition GOG\SKSE\)
- "installed at SkyrimSE+803DF0 (ID 44706, AE 1.6.1170) ...",
  "installed at SkyrimSE+806020 (ID 44706, AE 1.6.1179) ...",
  "installed at SkyrimSE+7A99E0 (ID 44706, AE 1.6.659) ...",
  "installed at SkyrimSE+818C50 (ID 44706, AE 1.7.104) ..." or
  "installed at SkyrimSE+76A5E0 (ID 43484, SE 1.5.97) ...": working.
- "not installed: this fix is inactive ...": the game code it relies on
  isn't the original, so it left your game alone. Nothing is broken; the
  game is safe to play, just without this fix. The lines above it say why:
  - "it has been hooked: it now jumps into SomeMod.dll": that mod changed
    the same game code. The two can't both be active; this one steps aside.
  - "the code itself differs": your SkyrimSE.exe isn't the original 1.6.1170,
    1.6.1179, 1.6.659, 1.7.104 or 1.5.97 build (a modified or repacked copy).
  If you report it, paste those lines: they're all that's needed.
- "gave up after ... ms waiting for a combat group's lock ...": a combat group
  was locked for half a second or more. Most likely the freeze this fixes.
- "waited ... ms for a combat group's lock, then got it": a slow moment that
  the fix didn't need to step in for.
No log file at all: SKSE didn't load the plugin. Check skse64.log for the
reason; on any version other than 1.6.1170, 1.6.1179, 1.6.659, 1.7.104 or 1.5.97,
that's expected.

TROUBLESHOOTING
- Still freezing in combat? Keep CombatGroupDeadlockFix.log and a crash or
  freeze dump, and report them. Not every combat freeze is this one.
- NPCs ignoring enemies right after a "gave up" line? Report it with the log.
  That is the one known side effect, and it should not last.

COMPATIBILITY
Works alongside other freeze and crash fixes, including Skyrim Freeze Fix NG
and Interrupt Package Deadlock Fix, which fix different freezes. If another
mod changes the same game code, this one refuses to install and logs it.

Not for other versions (1.6.640, 1.6.1130, other 1.7 builds and so on) or VR.
SE 1.5.97 support (from 1.1.0), AE 1.7.104 support (from 1.2.0) and GOG AE
1.6.1179 support (from 1.2.1) are new: please report how they go.

GPL-3.0-or-later with the Modding Exception (CombatGroupDeadlockFix-LICENSE.txt
and CombatGroupDeadlockFix-EXCEPTIONS.md). Source and technical notes:
https://github.com/kezc7/CombatGroupDeadlockFix
