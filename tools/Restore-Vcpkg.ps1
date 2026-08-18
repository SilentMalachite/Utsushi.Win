<#
.SYNOPSIS
    vcpkg マニフェスト（vcpkg.json）の依存をリポジトリ内 vcpkg_installed へ復元する。

.DESCRIPTION
    CLAUDE.md §2.1 のとおり Catch2 のみを vcpkg マニフェストモードで取得する。
    トリプレットは x64-windows-static-md（静的ライブラリ + 動的 CRT /MD）。
    Directory.Build.props の RuntimeLibrary=MultiThreaded(Debug)DLL と一致させるため。

    vcpkg.exe は次の順で探す。
      1. 環境変数 VCPKG_ROOT（GitHub Actions では VCPKG_INSTALLATION_ROOT も見る）
      2. Visual Studio 同梱の VC\vcpkg
#>
[CmdletBinding()]
param(
    [string] $Triplet = 'x64-windows-static-md'
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot

function Find-Vcpkg {
    foreach ($root in @($env:VCPKG_ROOT, $env:VCPKG_INSTALLATION_ROOT)) {
        if ($root -and (Test-Path (Join-Path $root 'vcpkg.exe'))) {
            return (Join-Path $root 'vcpkg.exe')
        }
    }

    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path $vswhere) {
        $vsPath = & $vswhere -latest -products * -property installationPath
        if ($vsPath) {
            $candidate = Join-Path $vsPath 'VC\vcpkg\vcpkg.exe'
            if (Test-Path $candidate) { return $candidate }
        }
    }

    throw 'vcpkg.exe が見つかりません。VCPKG_ROOT を設定するか、Visual Studio の vcpkg コンポーネントを導入してください。'
}

$vcpkg = Find-Vcpkg
Write-Host "vcpkg: $vcpkg"
Write-Host "triplet: $Triplet"

& $vcpkg install `
    --triplet $Triplet `
    --x-manifest-root="$repoRoot" `
    --x-install-root="$(Join-Path $repoRoot 'vcpkg_installed')"

if ($LASTEXITCODE -ne 0) {
    throw "vcpkg install が失敗しました (exit $LASTEXITCODE)。"
}

Write-Host '復元が完了しました。'
