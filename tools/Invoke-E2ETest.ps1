<#
.SYNOPSIS
    utsushi-cli の E2E 検証（CLAUDE.md §7 Phase 2 / Phase 5）。

.DESCRIPTION
    fixture を生成し、CLI を実際に走らせて出力と終了コードを検査する。
    CI（GitHub Actions）からも手元からも同じものを実行する。

    検査するのは §7 Phase 2 の受け入れ基準:
      - p12.pdf を 150dpi で変換すると 12 個の PNG ができ、寸法が計算値と一致する
      - .tmp が 1 つも残らない
      - --pages で対象を絞れる
      - --password が仕様どおり動く
      - 終了コードが 0 / 1 / 2 の規約どおり

.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File tools\Invoke-E2ETest.ps1
#>
[CmdletBinding()]
param(
    [string] $Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$cli      = Join-Path $repoRoot "build\bin\x64\$Configuration\utsushi-cli.exe"
$fixtures = Join-Path $repoRoot 'tests\fixtures'

if (-not (Test-Path $cli)) {
    throw "utsushi-cli が見つかりません: $cli"
}

$failures = 0
function Check([string] $label, [bool] $ok, [string] $detail = '') {
    $mark = if ($ok) { 'OK  ' } else { 'NG  ' }
    Write-Host ("{0}{1}{2}" -f $mark, $label, $(if ($detail) { " — $detail" } else { '' }))
    if (-not $ok) { $script:failures++ }
}

# PNG の IHDR から寸法を読む。デコーダに依存しない。
function Get-PngSize([string] $path) {
    $bytes = [System.IO.File]::ReadAllBytes($path)
    if ($bytes.Length -lt 24) { return @(0, 0) }
    $w = ([int]$bytes[16] -shl 24) -bor ([int]$bytes[17] -shl 16) -bor ([int]$bytes[18] -shl 8) -bor [int]$bytes[19]
    $h = ([int]$bytes[20] -shl 24) -bor ([int]$bytes[21] -shl 16) -bor ([int]$bytes[22] -shl 8) -bor [int]$bytes[23]
    return @($w, $h)
}

function Invoke-Cli([string[]] $cliArgs) {
    $out = New-TemporaryFile
    $err = New-TemporaryFile
    $p = Start-Process -FilePath $cli -ArgumentList $cliArgs -NoNewWindow -Wait -PassThru `
                       -RedirectStandardOutput $out -RedirectStandardError $err
    $result = [pscustomobject]@{
        ExitCode = $p.ExitCode
        StdOut   = [System.IO.File]::ReadAllText($out, [System.Text.Encoding]::UTF8)
        StdErr   = [System.IO.File]::ReadAllText($err, [System.Text.Encoding]::UTF8)
    }
    Remove-Item $out, $err -Force -ErrorAction SilentlyContinue
    return $result
}

# fixture が無ければ生成する。
if (-not (Test-Path (Join-Path $fixtures 'p12.pdf'))) {
    & (Join-Path $PSScriptRoot 'New-FixturePdf.ps1') | Out-Null
}

$work = Join-Path ([System.IO.Path]::GetTempPath()) ('utsushi-e2e-' + [System.Diagnostics.Process]::GetCurrentProcess().Id)
if (Test-Path $work) { Remove-Item $work -Recurse -Force }
New-Item -ItemType Directory -Path $work | Out-Null

try {
    # --- 1. 全ページ変換 ---
    $out1 = Join-Path $work 'all'
    $r = Invoke-Cli @((Join-Path $fixtures 'p12.pdf'), '-o', $out1, '--dpi', '150', '--json')
    Check '全ページ変換の終了コードが 0' ($r.ExitCode -eq 0) "exit=$($r.ExitCode)"

    $png = @(Get-ChildItem $out1 -Filter *.png | Sort-Object Name)
    Check 'PNG が 12 個できる' ($png.Count -eq 12) "count=$($png.Count)"
    Check 'ファイル名が p12_01.png 〜 p12_12.png' `
          ($png.Count -eq 12 -and $png[0].Name -eq 'p12_01.png' -and $png[11].Name -eq 'p12_12.png')
    Check '.tmp が残らない' (@(Get-ChildItem $out1 -Filter *.tmp).Count -eq 0)

    if ($png.Count -gt 0) {
        $size = Get-PngSize $png[0].FullName
        Check '寸法が computePixelSize の計算値と一致する（1240 x 1754）' `
              ($size[0] -eq 1240 -and $size[1] -eq 1754) "$($size[0]) x $($size[1])"
    }
    Check 'JSON に succeeded が出る' ($r.StdOut -match '"succeeded":\s*12')

    # --- 2. ページを絞る ---
    $out2 = Join-Path $work 'subset'
    $r = Invoke-Cli @((Join-Path $fixtures 'p12.pdf'), '-o', $out2, '--pages', '2,5')
    $names = @(Get-ChildItem $out2 -Filter *.png | Sort-Object Name | ForEach-Object { $_.Name })
    Check '--pages 2,5 で 2 ファイルだけできる' `
          ($r.ExitCode -eq 0 -and $names.Count -eq 2 -and $names[0] -eq 'p12_02.png' -and $names[1] -eq 'p12_05.png') `
          ($names -join ',')

    # --- 3. ページごとに寸法が変わる ---
    $out3 = Join-Path $work 'mixed'
    $r = Invoke-Cli @((Join-Path $fixtures 'mixed.pdf'), '-o', $out3, '--scale', '1.0')
    $sizes = @(Get-ChildItem $out3 -Filter *.png | Sort-Object Name | ForEach-Object { (Get-PngSize $_.FullName) -join 'x' })
    Check 'mixed.pdf はページごとに寸法が変わる' `
          ($r.ExitCode -eq 0 -and ($sizes | Select-Object -Unique).Count -eq 3) ($sizes -join ' / ')

    # --- 4. パスワード ---
    $r = Invoke-Cli @((Join-Path $fixtures 'locked.pdf'), '-o', (Join-Path $work 'lock-a'))
    Check 'パスワード無しで開くと開始前エラー（2）' ($r.ExitCode -eq 2) "exit=$($r.ExitCode)"
    Check '  日本語で理由が出る' ($r.StdErr -match 'パスワード')

    $r = Invoke-Cli @((Join-Path $fixtures 'locked.pdf'), '-o', (Join-Path $work 'lock-b'), '--password', 'wrong')
    Check '誤ったパスワードでも開始前エラー（2）' ($r.ExitCode -eq 2) "exit=$($r.ExitCode)"

    $out4 = Join-Path $work 'lock-c'
    $r = Invoke-Cli @((Join-Path $fixtures 'locked.pdf'), '-o', $out4, '--password', 'test1234')
    Check '正しいパスワードで変換できる（0）' `
          ($r.ExitCode -eq 0 -and @(Get-ChildItem $out4 -Filter *.png).Count -eq 1) "exit=$($r.ExitCode)"

    # --- 5. 一部失敗 ---
    $r = Invoke-Cli @((Join-Path $fixtures 'huge.pdf'), '-o', (Join-Path $work 'huge'))
    Check 'huge.pdf は一部失敗（1）' ($r.ExitCode -eq 1) "exit=$($r.ExitCode)"
    Check '  日本語で理由が出る' ($r.StdOut -match '大きすぎます')

    # --- 6. JPEG 出力（ADR 008）---
    $out6 = Join-Path $work 'jpeg'
    $r = Invoke-Cli @((Join-Path $fixtures 'p9.pdf'), '-o', $out6, '--dpi', '96', '--format', 'jpeg')
    $jpg = @(Get-ChildItem $out6 -Filter *.jpg | Sort-Object Name)
    Check 'JPEG が 9 個できて拡張子が .jpg' `
          ($r.ExitCode -eq 0 -and $jpg.Count -eq 9 -and $jpg[0].Name -eq 'p9_1.jpg') "count=$($jpg.Count)"
    if ($jpg.Count -gt 0) {
        $head = [System.IO.File]::ReadAllBytes($jpg[0].FullName)[0..1]
        Check '  中身が JPEG（SOI マーカがある）' ($head[0] -eq 0xFF -and $head[1] -eq 0xD8)
    }

    $r = Invoke-Cli @((Join-Path $fixtures 'p1.pdf'), '-o', (Join-Path $work 'jpeg-bad'),
                      '--format', 'jpeg', '--transparent')
    Check 'JPEG と --transparent の併用は開始前エラー（2）' ($r.ExitCode -eq 2) "exit=$($r.ExitCode)"

    # --- 7. 複数 PDF の一括処理（ADR 009）---
    $batchIn = Join-Path $work 'batch-in'
    New-Item -ItemType Directory -Path (Join-Path $batchIn 'sub') -Force | Out-Null
    Copy-Item (Join-Path $fixtures 'p1.pdf') (Join-Path $batchIn 'one.pdf')
    Copy-Item (Join-Path $fixtures 'p9.pdf') (Join-Path $batchIn 'sub\nine.pdf')

    $batchOut = Join-Path $work 'batch-out'
    $r = Invoke-Cli @($batchIn, '-o', $batchOut, '--dpi', '72', '--json')
    $batchPng = @(Get-ChildItem $batchOut -Filter *.png | Sort-Object Name | ForEach-Object { $_.Name })
    Check 'フォルダを渡すと配下の PDF を再帰的に変換する' `
          ($r.ExitCode -eq 0 -and $batchPng.Count -eq 10) "count=$($batchPng.Count)"
    Check '  stem は元のファイル名になる' `
          (($batchPng -contains 'one_1.png') -and ($batchPng -contains 'nine_9.png'))
    Check '  JSON にファイル単位の集計が出る' ($r.StdOut -match '"files":\s*2')
    Check '  .tmp が残らない' (@(Get-ChildItem $batchOut -Filter *.tmp).Count -eq 0)

    $r = Invoke-Cli @($batchIn, '-o', (Join-Path $work 'batch-stem'), '--stem', 'doc')
    Check '複数入力で --stem を指定すると開始前エラー（2）' ($r.ExitCode -eq 2) "exit=$($r.ExitCode)"

    # --- 8. 開始前エラー ---
    $r = Invoke-Cli @((Join-Path $repoRoot 'does-not-exist.pdf'), '-o', (Join-Path $work 'none'))
    Check '存在しないファイルは開始前エラー（2）' ($r.ExitCode -eq 2) "exit=$($r.ExitCode)"

    $r = Invoke-Cli @((Join-Path $fixtures 'p12.pdf'), '-o', (Join-Path $work 'bad'), '--pages', '99')
    Check '不正なページ範囲は開始前エラー（2）' ($r.ExitCode -eq 2) "exit=$($r.ExitCode)"

    $r = Invoke-Cli @('--version')
    Check '--version が 0 で終わる' ($r.ExitCode -eq 0 -and $r.StdOut -match 'utsushi-cli')

    $r = Invoke-Cli @('--help')
    Check '--help が 0 で終わる' ($r.ExitCode -eq 0 -and $r.StdOut -match '使い方')
}
finally {
    Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
}

Write-Host ''
if ($failures -gt 0) {
    throw "E2E 検証に失敗しました（$failures 件）。"
}
Write-Host 'E2E 検証: すべて OK'
