# SPDX-FileCopyrightText: 2026 David Kendig
# SPDX-License-Identifier: AGPL-3.0-only
[CmdletBinding()]
param([ValidateSet('Release', 'Debug', 'RelWithDebInfo')][string]$Configuration = 'Release')

$ErrorActionPreference = 'Stop'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (Test-Path -LiteralPath $vswhere) {
    $installation = & $vswhere -products '*' -latest -version '[17.0,19.0)' -format json `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.VisualStudio.Component.VC.CMake.Project |
        ConvertFrom-Json
}
if (!$installation) {
    throw 'Install Visual Studio 2026 or 2022 Build Tools with Desktop development with C++, the Windows SDK and C++ CMake tools for Windows.'
}
$cmake = Join-Path $installation.installationPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$generator = if ($installation.installationVersion -like '18.*') { 'Visual Studio 18 2026' } else { 'Visual Studio 17 2022' }
$build = Join-Path $PSScriptRoot 'build'

& (Join-Path $PSScriptRoot 'tools\Dependencies.ps1')
& $cmake -S $PSScriptRoot -B $build -G $generator -A x64
if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
& $cmake --build $build --config $Configuration --parallel
if ($LASTEXITCODE) { throw 'OBS Live Dashboard compilation failed.' }
& $cmake --install $build --config $Configuration --prefix $PSScriptRoot
if ($LASTEXITCODE) { throw 'Could not stage the application. Close OBS Live Dashboard and any AI assistant connected to it before rebuilding.' }
Write-Host "Ready: $(Join-Path $PSScriptRoot 'OBS Live Dashboard.exe')"
