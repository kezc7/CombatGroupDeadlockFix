set_xmakever('3.0.1')
includes('lib/commonlibsse-ng')

set_project('CombatGroupDeadlockFix')
set_version('1.2.2')
set_license('GPL-3.0-or-later')

set_languages('c++23')
set_warnings('allextra')
set_policy('package.requires_lock', true)
set_toolset('msvc', 'ninja')

add_rules('mode.debug', 'mode.releasedbg', 'mode.release')

-- Skyrim AE 1.6.1170, GOG AE 1.6.1179, GOG AE 1.6.659 (experimental), AE 1.7.104 and SE 1.5.97 (one DLL). Configure once with:
--   xmake f -P . -y -p windows -a x64 -m release --skyrim_se=y --skyrim_ae=y --skyrim_vr=n
target('CombatGroupDeadlockFix')
    add_deps('commonlibsse-ng')
    add_rules('commonlib.plugin')
    on_load(function(target)
        target:data_set('commonlib.plugin.config', {
            name        = 'CombatGroupDeadlockFix',
            author      = 'KezC7',
            description = "Stops the combat group check waiting forever on a combat group lock (vanilla deadlock)."
        })
    end)
    add_files('src/**.cpp')
    add_includedirs('src')
    set_pcxxheader('src/pch.h')

-- The bounded read-lock, run against a model of the game's lock (tests/locktest.cpp).
-- Not built by default:  xmake build locktest  then  xmake run locktest
target('locktest')
    set_kind('binary')
    set_default(false)
    set_arch('x64')
    add_files('tests/locktest.cpp')
    add_includedirs('src')
    add_defines('NOMINMAX', 'WIN32_LEAN_AND_MEAN')

-- The per-runtime tables (src/GameFingerprints.h) and the failed-check explanations (src/Explain.h).
-- Not built by default:  xmake build runtimetest  then  xmake run runtimetest
target('runtimetest')
    set_kind('binary')
    set_default(false)
    set_arch('x64')
    add_files('tests/runtimetest.cpp')
    add_includedirs('src')
    add_defines('NOMINMAX', 'WIN32_LEAN_AND_MEAN')
