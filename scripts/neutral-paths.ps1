# Release builds: the compiler and the linker record source, library and working-directory paths in the DLL and PDB.
# Build through a temporary drive with neutral names, so they read \src\..., \pkgs\... and nothing of this machine.
#   $n = Enter-NeutralPaths <repo root> <xmake folder>   ... build from $n.Root ...   Exit-NeutralPaths $n

function Enter-NeutralPaths([string]$Root, [string]$GlobalDir) {
    $root = (Resolve-Path -LiteralPath $Root).Path
    $global = (Resolve-Path -LiteralPath $GlobalDir).Path
    $staging = Join-Path (Join-Path (Split-Path -Parent $global) 'neutral-roots') "CombatGroupDeadlockFix-$([guid]::NewGuid())"
    $names = 'CL', '_LINK_', 'XMAKE_GLOBALDIR', 'XMAKE_PKG_INSTALLDIR', 'XMAKE_PKG_CACHEDIR', 'XMAKE_TMPDIR', 'TMP', 'TEMP'
    $state = [pscustomobject]@{ Drive = $null; Root = $null; Staging = $staging; Links = @(); Saved = @{} }
    foreach ($name in $names) { $state.Saved[$name] = [Environment]::GetEnvironmentVariable($name) }

    try {
        New-Item -ItemType Directory -Path (Join-Path $staging 'src') -Force | Out-Null
        $targets = [ordered]@{ 'src\CombatGroupDeadlockFix' = $root; 'pkgs' = $global }
        foreach ($name in $targets.Keys) {
            $link = Join-Path $staging $name
            New-Item -ItemType Junction -Path $link -Target $targets[$name] | Out-Null
            $state.Links += $link
        }
        $used = @([IO.DriveInfo]::GetDrives() | ForEach-Object { $_.Name[0].ToString().ToUpperInvariant() })
        foreach ($letter in 'W', 'V', 'U', 'T', 'S', 'R', 'O', 'N', 'M', 'I') {
            if ($letter -in $used) { continue }
            & subst "${letter}:" $staging | Out-Host
            if ($LASTEXITCODE -ne 0) { continue }  # another build may have claimed the drive
            $state.Drive = "${letter}:"
            break
        }
        if (-not $state.Drive) { throw 'No free drive letter for the neutral build paths.' }
        $drive = $state.Drive
        $state.Root = "$drive\src\CombatGroupDeadlockFix"
        $env:XMAKE_GLOBALDIR = "$drive\pkgs"
        # Share the download cache; keep release libraries apart from those built with local paths.
        $env:XMAKE_PKG_INSTALLDIR = "$drive\pkgs\release\packages"
        $env:XMAKE_PKG_CACHEDIR = "$drive\pkgs\cache"
        $env:XMAKE_TMPDIR = "$drive\pkgs\tmp"
        $env:TMP = $env:TEMP = $env:XMAKE_TMPDIR
        $maps = @('src\CombatGroupDeadlockFix\src', 'src\CombatGroupDeadlockFix\tests', 'src\CombatGroupDeadlockFix\lib\commonlibsse-ng',
            'src\CombatGroupDeadlockFix\build', 'pkgs\release\packages', 'pkgs\tmp')
        $env:CL = (@('/experimental:deterministic') + @($maps | ForEach-Object { "/pathmap:$drive\$_=\$_" })) -join ' '
        $env:_LINK_ = '/PDBALTPATH:%_PDB%'
        Write-Host "Neutral build paths: $($state.Root) and $env:XMAKE_GLOBALDIR"
        return $state
    } catch {
        Exit-NeutralPaths $state
        throw
    }
}

function Exit-NeutralPaths($State) {
    foreach ($name in $State.Saved.Keys) { [Environment]::SetEnvironmentVariable($name, $State.Saved[$name]) }
    if ($State.Drive) {
        & subst $State.Drive /D | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "Could not remove temporary drive $($State.Drive)" }
    }
    # Directory.Delete without recursion removes only a junction, never its target.
    foreach ($link in $State.Links) { [IO.Directory]::Delete($link, $false) }
    $sources = Join-Path $State.Staging 'src'
    if ([IO.Directory]::Exists($sources)) { [IO.Directory]::Delete($sources, $false) }
    if ([IO.Directory]::Exists($State.Staging)) { [IO.Directory]::Delete($State.Staging, $false) }
}
