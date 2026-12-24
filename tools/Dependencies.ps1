# SPDX-FileCopyrightText: 2026 David Kendig
# SPDX-License-Identifier: AGPL-3.0-only
# Downloads are cached locally. Check the pinned SHA-256 values even on offline rebuilds.
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$root = Split-Path -Parent $PSScriptRoot
$deps = Join-Path $root 'deps'
$models = Join-Path $root 'models'
[void][IO.Directory]::CreateDirectory($deps)
[void][IO.Directory]::CreateDirectory($models)
Add-Type -AssemblyName System.IO.Compression.FileSystem

function Get-CheckedFile([string]$Path, [string]$Url, [string]$Sha256) {
    $cached = Test-Path -LiteralPath $Path -PathType Leaf
    $file = $Path
    if (!$cached) {
        Write-Host "Downloading $(Split-Path $Path -Leaf)..."
        $file = "$Path.download"
        Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $file
    }
    if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $Sha256) {
        throw "SHA-256 mismatch for $file. Check the file and its source before retrying."
    }
    if (!$cached) { Move-Item -LiteralPath $file -Destination $Path }
}

function Get-NativePackage([string]$Name, [string]$Package, [string]$Version, [string]$Sha256) {
    $archive = Join-Path $deps "$Name.zip"
    $url = "https://api.nuget.org/v3-flatcontainer/$Package/$Version/$Package.$Version.nupkg"
    Get-CheckedFile $archive $url $Sha256
    # Extract only the required headers and x64 libraries from the verified package.
    $zip = [IO.Compression.ZipFile]::OpenRead($archive)
    try {
        foreach ($entry in $zip.Entries) {
            $path = $entry.FullName
            if ($path -notlike 'build/native/include/*.h' -and
                $path -notlike 'include/*.h' -and
                $path -notlike 'runtimes/win-x64/native/onnxruntime*.dll' -and
                $path -ne 'runtimes/win-x64/native/onnxruntime.lib' -and
                $path -ne 'bin/x64-win/DirectML.dll' -and
                $path -ne 'build/native/x64/WebView2LoaderStatic.lib') {
                continue
            }
            $target = Join-Path (Join-Path $deps $Name) $path
            [void][IO.Directory]::CreateDirectory((Split-Path -Parent $target))
            [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $target, $true)
        }
    } finally {
        $zip.Dispose()
    }
}

Get-NativePackage 'ort' 'microsoft.ml.onnxruntime.directml' '1.22.0' `
    '29F9872D786236B79AA83F94482F3A17C14297E4833768D6D0ED4883EE732E60'
Get-NativePackage 'dml' 'microsoft.ai.directml' '1.15.4' `
    '4E7CB7DDCE8CF837A7A75DC029209B520CA0101470FCDF275C1F49736A3615B9'
Get-NativePackage 'webview2' 'microsoft.web.webview2' '1.0.3537.50' `
    '5EA526BBD728ADDA0DA4D31219267E96460494A427E4894C4E09D9F320F4B9AA'
Get-CheckedFile (Join-Path $deps 'httplib.h') `
    'https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.28.0/httplib.h' `
    '9E5CAFAA227DAD5C10E837990A736CECAFF03258F50D37067CEDEEE1DBA5D344'
Get-CheckedFile (Join-Path $deps 'json.hpp') `
    'https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp' `
    'AAF127C04CB31C406E5B04A63F1AE89369FCCDE6D8FA7CDDA1ED4F32DFC5DE63'
Get-CheckedFile (Join-Path $models 'rvm_mobilenetv3_fp32.onnx') `
    'https://github.com/PeterL1n/RobustVideoMatting/releases/download/v1.0.0/rvm_mobilenetv3_fp32.onnx' `
    '88D4531297118F595BF2FD60F6F566AEC2E559393802D1F436C380F0CBBD2828'
