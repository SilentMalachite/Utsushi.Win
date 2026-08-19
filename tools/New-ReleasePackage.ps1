<#
.SYNOPSIS
    配布用 ZIP を作る（CLAUDE.md §4.8 / §7 Phase 5）。

.DESCRIPTION
    アンパッケージ + 自己完結の配布物を組み立てて ZIP にする。展開するだけで動く形にする。
    インストーラは作らない。

    同梱するもの:
      Utsushi.exe と Windows App SDK 自己完結の実行時ファイル一式
      utsushi-cli.exe
      Visual C++ 実行時 DLL（VC++ 再頒布可能パッケージ未導入の環境でも動くように）
      LICENSE / README / CHANGELOG

    同梱しないもの:
      .pdb / .lib / .exp（デバッグ・リンク用）
      Windows ML（onnxruntime.dll / DirectML.dll）。本アプリは一切使わないため。
      -IncludeWindowsML を付けると同梱する。

    最後に、組み立てた配布物を実際に起動して動くことを確かめる。
    Windows App SDK の更新で ML が起動時に必須になった場合、ここで気づける。

.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File tools\New-ReleasePackage.ps1
#>
[CmdletBinding()]
param(
    [string] $Configuration = 'Release',
    [switch] $SkipBuild,
    [switch] $IncludeWindowsML,
    [switch] $SkipSmokeTest
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot

function Find-MSBuild {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) { throw 'vswhere.exe が見つかりません。' }
    $path = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild `
                       -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
    if (-not $path) { throw 'MSBuild が見つかりません。' }
    return $path
}

# Version.cpp を唯一の版数の出所にする。
function Get-Version {
    $source = Join-Path $repoRoot 'src\UtsushiCore\src\Version.cpp'
    $text   = [System.IO.File]::ReadAllText($source, [System.Text.Encoding]::UTF8)
    if ($text -notmatch 'return\s+L"([^"]+)"') { throw 'Version.cpp から版数を読めません。' }
    return $Matches[1]
}

function Copy-VCRuntime([string] $destination) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vsPath  = & $vswhere -latest -products * -property installationPath
    $redist  = Join-Path $vsPath 'VC\Redist\MSVC'
    if (-not (Test-Path $redist)) {
        Write-Warning 'VC++ 実行時 DLL が見つかりません。配布先に再頒布可能パッケージが必要になります。'
        return 0
    }

    $crt = Get-ChildItem $redist -Directory |
           Sort-Object Name -Descending |
           ForEach-Object { Get-ChildItem (Join-Path $_.FullName 'x64') -Directory -Filter '*.CRT' -EA SilentlyContinue } |
           Select-Object -First 1
    if (-not $crt) {
        Write-Warning 'x64 の CRT フォルダが見つかりません。'
        return 0
    }

    $files = Get-ChildItem $crt.FullName -Filter *.dll
    $files | Copy-Item -Destination $destination -Force
    return $files.Count
}

$version = Get-Version
Write-Host "版数: $version"

if (-not $SkipBuild) {
    $msbuild = Find-MSBuild
    Write-Host "ビルド中: $Configuration|x64"
    & $msbuild (Join-Path $repoRoot 'Utsushi.sln') /t:Restore `
        /p:Configuration=$Configuration /p:Platform=x64 /v:minimal /nologo
    if ($LASTEXITCODE -ne 0) { throw "復元に失敗しました。" }
    & $msbuild (Join-Path $repoRoot 'Utsushi.sln') `
        /p:Configuration=$Configuration /p:Platform=x64 /v:minimal /nologo
    if ($LASTEXITCODE -ne 0) { throw "ビルドに失敗しました。" }
}

$binRoot = Join-Path $repoRoot "build\bin\x64\$Configuration"
$appRoot = Join-Path $binRoot 'UtsushiApp'
if (-not (Test-Path (Join-Path $appRoot 'Utsushi.exe'))) { throw "Utsushi.exe が見つかりません: $appRoot" }

$distRoot = Join-Path $repoRoot 'build\dist'
$stage    = Join-Path $distRoot "Utsushi-$version-win-x64"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Path $stage -Force | Out-Null

$excludedExtensions = @('.pdb', '.lib', '.exp', '.ilk')
$excludedNames      = if ($IncludeWindowsML) { @() } else { @('onnxruntime.dll', 'DirectML.dll') }

Get-ChildItem $appRoot -Recurse -File | ForEach-Object {
    if ($excludedExtensions -contains $_.Extension) { return }
    if ($excludedNames -contains $_.Name) { return }

    $relative = $_.FullName.Substring($appRoot.Length).TrimStart('\')
    $target   = Join-Path $stage $relative
    $folder   = Split-Path -Parent $target
    if (-not (Test-Path $folder)) { New-Item -ItemType Directory -Path $folder -Force | Out-Null }
    Copy-Item $_.FullName $target -Force
}

Copy-Item (Join-Path $binRoot 'utsushi-cli.exe') $stage -Force
$crtCount = Copy-VCRuntime $stage

foreach ($doc in @('LICENSE', 'README.md', 'README.en.md', 'CHANGELOG.md')) {
    $source = Join-Path $repoRoot $doc
    if (Test-Path $source) { Copy-Item $source $stage -Force }
}

$staged = Get-ChildItem $stage -Recurse -File
Write-Host ("配布物: {0} ファイル / {1:N1} MB（VC 実行時 DLL {2} 個を含む）" -f `
            $staged.Count, (($staged | Measure-Object Length -Sum).Sum / 1MB), $crtCount)

# --- 組み立てたものが本当に動くか確かめる ---
if (-not $SkipSmokeTest) {
    $cli = Join-Path $stage 'utsushi-cli.exe'
    & $cli --version | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "配布物の utsushi-cli.exe が動きません（exit $LASTEXITCODE）。" }

    $app = Start-Process (Join-Path $stage 'Utsushi.exe') -PassThru
    $title = ''
    for ($i = 0; $i -lt 60 -and -not $title; $i++) {
        Start-Sleep -Milliseconds 250
        $app.Refresh()
        if ($app.HasExited) { break }
        $title = $app.MainWindowTitle
    }
    if ($app.HasExited -or -not $title) {
        if (-not $app.HasExited) { $app | Stop-Process -Force }
        throw '配布物の Utsushi.exe が起動しません。'
    }
    $app | Stop-Process -Force
    Write-Host "動作確認: utsushi-cli.exe と Utsushi.exe（'$title'）とも OK"
}

$zip = Join-Path $distRoot "Utsushi-$version-win-x64.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -CompressionLevel Optimal

Write-Host ("完成: {0}（{1:N1} MB）" -f $zip, ((Get-Item $zip).Length / 1MB))
