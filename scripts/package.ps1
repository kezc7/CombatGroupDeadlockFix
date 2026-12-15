# Builds CombatGroupDeadlockFix in release through neutral paths (scripts\neutral-paths.ps1), runs the lock and
# runtime tests, packages it as an installable mod and checks that the DLL holds no local paths (pdbpaths.py):
#   dist/CombatGroupDeadlockFix-<version>/SKSE/Plugins/CombatGroupDeadlockFix.dll (+ readme, licence, third-party notices)
#   dist/CombatGroupDeadlockFix-<version>.zip
# Run from PowerShell 7:  pwsh -File scripts\package.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$version = (Select-String -Path (Join-Path $root 'xmake.lua') -Pattern "^set_version\('([^']+)'\)").Matches[0].Groups[1].Value
if (-not $version) { throw 'no set_version in xmake.lua' }

# xmake keeps its packages, cache and temporary files in this mod's own folder, never the user folder.
$globalDir = Join-Path ([IO.Path]::GetPathRoot($root)) 'xmake-global\CombatGroupDeadlockFix'
New-Item -ItemType Directory -Force -Path $globalDir, (Join-Path $globalDir 'release\packages'),
    (Join-Path $globalDir 'cache'), (Join-Path $globalDir 'tmp') | Out-Null
# With this set, tools started by the build can't find programs beside themselves.
Remove-Item Env:NoDefaultCurrentDirectoryInExePath -ErrorAction SilentlyContinue

# Every package the lock pins must already be installed: a release build downloads nothing.
foreach ($m in [regex]::Matches([IO.File]::ReadAllText((Join-Path $root 'xmake-requires.lock')), '\["([a-z0-9]+)[ #]')) {
    $pkg = $m.Groups[1].Value
    if ($pkg -eq 'cmake') { continue }  # from the system
    $dir = Join-Path $globalDir "release\packages\$($pkg[0])\$pkg"
    if (-not (Test-Path -LiteralPath $dir)) { throw "package $pkg isn't installed in $dir; a release build downloads nothing (copy it from a neutral build's release\packages)" }
}

# A release always starts from an empty build\ and .xmake\: MSVC merges type records from earlier builds, with their
# local paths, into the shared compile PDB, and /pathmap only rewrites the paths it sees in this run.
foreach ($dir in @((Join-Path $root 'build'), (Join-Path $root '.xmake'))) {
    if (Test-Path -LiteralPath $dir) { Remove-Item -LiteralPath $dir -Recurse -Force }
}
$lockPath = Join-Path $root 'xmake-requires.lock'
$lockBefore = [IO.File]::ReadAllText($lockPath).Replace("`r`n", "`n")

. (Join-Path $PSScriptRoot 'neutral-paths.ps1')
$neutral = Enter-NeutralPaths $root $globalDir
$started = Get-Date
try {
    Push-Location -LiteralPath $neutral.Root
    # Always release, Visual Studio 2022 (MSVC 14.4x), whatever the tree was last configured for.
    xmake f -c -P $neutral.Root -y -p windows -a x64 -m release --vs=2022 --skyrim_se=y --skyrim_ae=y --skyrim_vr=n
    if ($LASTEXITCODE -ne 0) { throw 'configure failed' }
    xmake build -r -P $neutral.Root -y CombatGroupDeadlockFix
    if ($LASTEXITCODE -ne 0) { throw 'build failed' }
    xmake build -P $neutral.Root -y locktest
    if ($LASTEXITCODE -ne 0) { throw 'lock test build failed' }
    xmake run -P $neutral.Root locktest
    if ($LASTEXITCODE -ne 0) { throw 'lock test failed' }
    xmake build -P $neutral.Root -y runtimetest
    if ($LASTEXITCODE -ne 0) { throw 'runtime test build failed' }
    xmake run -P $neutral.Root runtimetest
    if ($LASTEXITCODE -ne 0) { throw 'runtime test failed' }
} finally {
    Pop-Location
    Exit-NeutralPaths $neutral
}
if ([IO.File]::ReadAllText($lockPath).Replace("`r`n", "`n") -ne $lockBefore) {
    throw 'the build changed xmake-requires.lock (a package recipe re-pin): commit it on purpose with its reason, or restore it'
}

$dll = Join-Path $root 'build\windows\x64\release\CombatGroupDeadlockFix.dll'
$dllInfo = Get-Item $dll
# xmake may skip an up-to-date link; a DLL older than the sources means a stale build.
$newestSource = Get-ChildItem (Join-Path $root 'src'), (Join-Path $root 'xmake.lua') -Recurse -File |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($dllInfo.LastWriteTime -lt $newestSource.LastWriteTime) { throw "stale DLL: $dll is older than $($newestSource.Name)" }
$fileVersion = $dllInfo.VersionInfo.FileVersion
if ($fileVersion -ne "$version.0") { throw "DLL file version $fileVersion doesn't match $version" }

$name = "CombatGroupDeadlockFix-$version"
$stage = Join-Path $root "dist\$name"
$plugins = Join-Path $stage 'SKSE\Plugins'
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force $plugins | Out-Null
Copy-Item -Force $dll $plugins
Copy-Item -Force (Join-Path $root 'release\CombatGroupDeadlockFix-readme.txt') $plugins
Copy-Item (Join-Path $root 'LICENSE') (Join-Path $plugins 'CombatGroupDeadlockFix-LICENSE.txt')
Copy-Item (Join-Path $root 'EXCEPTIONS.md') (Join-Path $plugins 'CombatGroupDeadlockFix-EXCEPTIONS.md')
Copy-Item (Join-Path $root 'THIRD_PARTY_NOTICES.txt') (Join-Path $plugins 'CombatGroupDeadlockFix-THIRD_PARTY_NOTICES.txt')

$zip = Join-Path $root "dist\$name.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
& "$env:SystemRoot\System32\tar.exe" -a -cf $zip -C $stage SKSE
if ($LASTEXITCODE -ne 0) { throw 'zip failed' }

# No local paths in the DLL: neutral paths only.
$pdbpaths = Join-Path (Split-Path -Parent (Split-Path -Parent $root)) 'DovahSuite PO\tools\po\pdbpaths.py'
if (-not (Test-Path -LiteralPath $pdbpaths)) { $pdbpaths = Join-Path (Split-Path -Parent $root) 'DovahSuite PO\tools\po\pdbpaths.py' }
& python -I $pdbpaths $zip
if ($LASTEXITCODE -ne 0) { throw "local paths in the DLL: see the list above; $zip is not a release" }

$hash = (Get-FileHash -Algorithm SHA256 $dll).Hash
Write-Host "Packaged: $zip"
Write-Host "DLL $fileVersion, SHA-256 $hash (built after $started)"
