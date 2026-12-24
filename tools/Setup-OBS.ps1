# SPDX-FileCopyrightText: 2026 David Kendig
# SPDX-License-Identifier: AGPL-3.0-only
# Without -Install, create a private scene collection for Scene Collection > Import.
[CmdletBinding()]
param(
    [string]$Url,
    [switch]$Install
)

$ErrorActionPreference = 'Stop'
if (!$Url) {
    $keyFile = Join-Path (Split-Path -Parent $PSScriptRoot) '.local\output.key'
    if (!(Test-Path -LiteralPath $keyFile)) { throw 'Start OBS Live Dashboard once to create a private browser source URL.' }
    $Url = 'http://127.0.0.1:17863/' + [IO.File]::ReadAllText($keyFile).Trim() + '/obs'
}
if ($Url -cnotmatch '\Ahttp://127\.0\.0\.1:17863/[a-fA-F0-9]{32}/obs\z') {
    throw 'Use the OBS output URL from this copy of OBS Live Dashboard.'
}

function Assert-ClosedLiveStream {
    if (Get-Process -Name obs64,obs32,obs -ErrorAction SilentlyContinue) {
        throw 'Close OBS Studio before installing the scene.'
    }
    $ini = Join-Path $obsRoot 'user.ini'
    if (!(Test-Path -LiteralPath $ini)) { $ini = Join-Path $obsRoot 'global.ini' }
    $active = @(Select-String -LiteralPath $ini -Pattern '^SceneCollection(File)?=' |
        ForEach-Object { $_.Line.Trim() })
    if ($active.Count -ne 2 -or $active -cnotcontains 'SceneCollection=LiveStream' -or
        ($active -cnotcontains 'SceneCollectionFile=LiveStream.json' -and
         $active -cnotcontains 'SceneCollectionFile=LiveStream')) {
        throw 'Only the active LiveStream collection supports direct installation. Omit -Install to export instead.'
    }
}

if ($Install) {
    $obsRoot = Join-Path $env:APPDATA 'obs-studio'
    Assert-ClosedLiveStream
    $target = Join-Path $obsRoot 'basic\scenes\LiveStream.json'
    $original = [IO.File]::ReadAllBytes($target)
    $mode = 'install'
} else {
    $target = Join-Path (Split-Path -Parent $PSScriptRoot) 'OBS Live Dashboard.json'
    $mode = 'export'
}

$stage = "$target.$([Guid]::NewGuid().ToString('N')).tmp"
try {
    # Keep the private URL out of the child process command line. Python's JSON
    # reader preserves case-sensitive keys and strings on both PS 5.1 and PS 7.
    $Url | & python.exe -I -B (Join-Path $PSScriptRoot 'setup_obs.py') $mode $target $stage
    if ($LASTEXITCODE -ne 0) { throw 'Could not prepare the OBS scene.' }
    if (![IO.File]::Exists($stage)) { return } # Already installed or exported.

    if ($Install) {
        Assert-ClosedLiveStream
        if (![Collections.StructuralComparisons]::StructuralEqualityComparer.Equals(
                $original, [IO.File]::ReadAllBytes($target))) {
            throw 'The OBS collection changed during setup. Please retry.'
        }
        $backup = "$target.OBSLiveDashboard-$(Get-Date -Format 'yyyyMMdd-HHmmss-fffffff').bak"
        [IO.File]::Replace($stage, $target, $backup)
        Write-Output "Added OBS Live Dashboard. Existing selection preserved. Backup saved to $backup"
    } else {
        [IO.File]::Move($stage, $target)
        Write-Output "Created $target for OBS Scene Collection > Import. Keep this file private."
    }
} finally {
    if ([IO.File]::Exists($stage)) { Remove-Item -LiteralPath $stage }
}
