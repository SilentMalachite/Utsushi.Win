<#
.SYNOPSIS
    UtsushiCore が WinRT / Win32 ヘッダに依存していないことを include グラフで確認する。

.DESCRIPTION
    CLAUDE.md §7 Phase 1 の受け入れ基準。
    「WinRT を触るのは PdfRenderer だけ」という不変条件（§1 / §6.1）を機械的に守るため、
    cl /showIncludes の出力を検査して winrt / Windows SDK の um ヘッダが 1 つも
    含まれていないことを確かめる。

    PdfRenderer.cpp は WinRT に触れてよい唯一の翻訳単位なので検査対象から外す。

.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File tools\Test-CoreIsWinRTFree.ps1
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$coreRoot = Join-Path $repoRoot 'src\UtsushiCore'

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) {
    throw 'vswhere.exe が見つかりません。Visual Studio が必要です。'
}

$vsPath  = & $vswhere -latest -products * -property installationPath
$vcvars  = Join-Path $vsPath 'VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path $vcvars)) {
    throw "vcvars64.bat が見つかりません: $vcvars"
}

# PdfRenderer.cpp だけは WinRT に触れてよい（§4.4）。
$sources = Get-ChildItem (Join-Path $coreRoot 'src') -Filter '*.cpp' |
    Where-Object { $_.Name -ne 'PdfRenderer.cpp' } |
    ForEach-Object { "src\$($_.Name)" }

if (-not $sources) {
    throw '検査対象のソースが見つかりません。'
}

Write-Host ('検査対象: {0}' -f ($sources -join ', '))

# /Zs は構文チェックのみ。オブジェクトファイルを作らない。
$clArgs = '/nologo /std:c++20 /permissive- /W4 /WX /EHsc /utf-8 /Zc:__cplusplus /Iinclude /showIncludes /Zs ' + ($sources -join ' ')
$command = 'call "{0}" >nul 2>&1 && cd /d "{1}" && cl {2}' -f $vcvars, $coreRoot, $clArgs

$output = & cmd.exe /c $command 2>&1
if ($LASTEXITCODE -ne 0) {
    $output | Write-Host
    throw "コンパイルに失敗しました (exit $LASTEXITCODE)。"
}

# ロケールによって "Note: including file:" と "メモ: インクルード ファイル:" が切り替わる。
$includeLines = $output | Where-Object { $_ -match 'including file:|インクルード ファイル:' }
$violations   = $includeLines | Where-Object { $_ -match '(?i)\\winrt\\|\\um\\|windows\.h' }

Write-Host ('総インクルード数: {0}' -f $includeLines.Count)

if ($violations) {
    Write-Host '--- WinRT / Win32 ヘッダを検出しました ---'
    $violations | Select-Object -First 20 | ForEach-Object { Write-Host $_ }
    throw ('UtsushiCore が WinRT / Win32 ヘッダに依存しています（{0} 件）。' -f $violations.Count)
}

Write-Host 'OK: UtsushiCore は WinRT / Win32 ヘッダに依存していません。'
