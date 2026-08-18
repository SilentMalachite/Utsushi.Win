<#
.SYNOPSIS
    テスト用 PDF（fixture）を決定的に生成する（CLAUDE.md §5.3）。

.DESCRIPTION
    外部ツールに依存せず、非圧縮の生 PDF をバイト単位で組み立てる。
    同じ入力からは常に同じバイト列が出るようにするため、日付やランダム値は一切埋め込まない。

    生成物（既定の出力先は tests\fixtures）:
      p1.pdf     1 ページ / A4 縦 595x842pt
      p9.pdf     9 ページ / A4 縦        （出力ファイル名の桁数境界の確認用）
      p12.pdf    12 ページ / A4 縦       （同上）
      mixed.pdf  3 ページ / A4 縦・A4 横・A3 縦（ページごとに寸法が変わる）
      tiny.pdf   1 ページ / 1x1pt        （最小サイズのクランプ確認）
      huge.pdf   1 ページ / 14400x14400pt（200 インチ角。DimensionTooLarge の発火確認）

    locked.pdf（パスワード test1234）はここでは生成しない。生成方法は
    tests\fixtures\README.md を参照。

.EXAMPLE
    pwsh -File tools\New-FixturePdf.ps1
#>
[CmdletBinding()]
param(
    [string] $OutputDirectory
)

$ErrorActionPreference = 'Stop'

if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path (Split-Path -Parent $PSScriptRoot) 'tests\fixtures'
}
if (-not (Test-Path $OutputDirectory)) {
    New-Item -ItemType Directory -Path $OutputDirectory | Out-Null
}

# PDF は 1 バイト = 1 文字として扱う。日本語は使わない（フォント埋め込みを避けるため）。
$encoding = [System.Text.Encoding]::ASCII

function New-PageContent {
    param(
        [double] $Width,
        [double] $Height,
        [int]    $PageNumber
    )

    # ページ全体を薄い灰色で塗り、外周に黒枠を引く。
    # レンダリング結果が「全面白」にならないので、寸法検証だけでなく目視確認にも使える。
    $lines = @(
        '0.85 0.85 0.85 rg',
        ('0 0 {0} {1} re f' -f $Width, $Height),
        '0 0 0 RG',
        ('1 1 {0} {1} re S' -f ($Width - 2), ($Height - 2))
    )

    # 1x1pt のような極小ページに文字を置いても意味がないので閾値で切る。
    if ($Width -ge 72 -and $Height -ge 72) {
        $fontSize = [Math]::Min(48, [Math]::Floor($Height / 8))
        $lines += 'BT'
        $lines += ('/F1 {0} Tf' -f $fontSize)
        $lines += ('{0} {1} Td' -f [Math]::Floor($Width / 8), [Math]::Floor($Height / 2))
        $lines += ('(Page {0}) Tj' -f $PageNumber)
        $lines += 'ET'
    }

    return ($lines -join "`n") + "`n"
}

function New-Pdf {
    param(
        [Parameter(Mandatory)] [string]   $Path,
        # 各ページの寸法。@{ Width = 595; Height = 842 } の配列。
        [Parameter(Mandatory)] [object[]] $Pages
    )

    $stream = [System.IO.MemoryStream]::new()
    $offsets = [System.Collections.Generic.List[int]]::new()

    function Write-Ascii {
        param([string] $Text)
        $bytes = $encoding.GetBytes($Text)
        $stream.Write($bytes, 0, $bytes.Length)
    }

    # オブジェクト番号: 1=Catalog, 2=Pages, 3+2i=Page(i), 4+2i=Contents(i), 最後=Font
    $pageCount  = $Pages.Count
    $fontObjNum = 3 + (2 * $pageCount)
    $totalObjs  = $fontObjNum

    Write-Ascii "%PDF-1.7`n"
    # バイナリコメント。PDF をテキストと誤判定させないための慣例。
    $stream.Write([byte[]]@(0x25, 0xE2, 0xE3, 0xCF, 0xD3, 0x0A), 0, 6)

    # 1: Catalog
    $offsets.Add([int]$stream.Position)
    Write-Ascii "1 0 obj`n<< /Type /Catalog /Pages 2 0 R >>`nendobj`n"

    # 2: Pages
    $kids = (0..($pageCount - 1) | ForEach-Object { '{0} 0 R' -f (3 + 2 * $_) }) -join ' '
    $offsets.Add([int]$stream.Position)
    Write-Ascii ("2 0 obj`n<< /Type /Pages /Kids [{0}] /Count {1} >>`nendobj`n" -f $kids, $pageCount)

    for ($i = 0; $i -lt $pageCount; $i++) {
        $page       = $Pages[$i]
        $pageObjNum = 3 + (2 * $i)
        $contentNum = $pageObjNum + 1
        $content    = New-PageContent -Width $page.Width -Height $page.Height -PageNumber ($i + 1)
        $contentLen = $encoding.GetByteCount($content)

        $offsets.Add([int]$stream.Position)
        Write-Ascii ("{0} 0 obj`n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 {1} {2}] /Resources << /Font << /F1 {3} 0 R >> >> /Contents {4} 0 R >>`nendobj`n" -f `
            $pageObjNum, $page.Width, $page.Height, $fontObjNum, $contentNum)

        $offsets.Add([int]$stream.Position)
        Write-Ascii ("{0} 0 obj`n<< /Length {1} >>`nstream`n{2}endstream`nendobj`n" -f $contentNum, $contentLen, $content)
    }

    # 最後: 標準 14 フォント。埋め込み不要なのでファイルが決定的かつ小さくなる。
    $offsets.Add([int]$stream.Position)
    Write-Ascii ("{0} 0 obj`n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>`nendobj`n" -f $fontObjNum)

    # xref テーブル。オフセットは 10 桁ゼロ詰め、各エントリはちょうど 20 バイト。
    $xrefOffset = [int]$stream.Position
    Write-Ascii ("xref`n0 {0}`n" -f ($totalObjs + 1))
    Write-Ascii "0000000000 65535 f `n"
    foreach ($offset in $offsets) {
        Write-Ascii ('{0:D10} 00000 n {1}' -f $offset, "`n")
    }

    Write-Ascii ("trailer`n<< /Size {0} /Root 1 0 R >>`nstartxref`n{1}`n%%EOF`n" -f ($totalObjs + 1), $xrefOffset)

    [System.IO.File]::WriteAllBytes($Path, $stream.ToArray())
    $stream.Dispose()

    Write-Host ('生成: {0} ({1} ページ, {2} バイト)' -f (Split-Path -Leaf $Path), $pageCount, (Get-Item $Path).Length)
}

# A4 縦 = 595x842pt, A4 横 = 842x595pt, A3 縦 = 842x1191pt
$a4Portrait  = @{ Width = 595;   Height = 842 }
$a4Landscape = @{ Width = 842;   Height = 595 }
$a3Portrait  = @{ Width = 842;   Height = 1191 }

New-Pdf -Path (Join-Path $OutputDirectory 'p1.pdf')  -Pages @($a4Portrait)
New-Pdf -Path (Join-Path $OutputDirectory 'p9.pdf')  -Pages (1..9  | ForEach-Object { $a4Portrait })
New-Pdf -Path (Join-Path $OutputDirectory 'p12.pdf') -Pages (1..12 | ForEach-Object { $a4Portrait })
New-Pdf -Path (Join-Path $OutputDirectory 'mixed.pdf') -Pages @($a4Portrait, $a4Landscape, $a3Portrait)
New-Pdf -Path (Join-Path $OutputDirectory 'tiny.pdf')  -Pages @(@{ Width = 1; Height = 1 })
# 200 インチ角 = 14400x14400pt。150dpi で 30000px を超え maxEdgePx(20000) に引っかかる。
New-Pdf -Path (Join-Path $OutputDirectory 'huge.pdf')  -Pages @(@{ Width = 14400; Height = 14400 })

Write-Host ('出力先: {0}' -f (Resolve-Path $OutputDirectory))
