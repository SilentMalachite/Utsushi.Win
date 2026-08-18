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

# --- 暗号化 PDF（locked.pdf）------------------------------------------------
#
# PDF 1.7 の標準セキュリティハンドラ R=2 / V=1（RC4 40bit）を自前で実装する。
# 外部ツールに依存しないという §5.3 の原則を保つため。
# アルゴリズム番号は PDF 仕様（ISO 32000-1）の 7.6.3 に対応する。

# パスワードのパディング文字列（Algorithm 2 で使う 32 バイトの定数）。
$passwordPad = [byte[]] @(
    0x28, 0xBF, 0x4E, 0x5E, 0x4E, 0x75, 0x8A, 0x41, 0x64, 0x00, 0x4E, 0x56, 0xFF, 0xFA, 0x01, 0x08,
    0x2E, 0x2E, 0x00, 0xB6, 0xD0, 0x68, 0x3E, 0x80, 0x2F, 0x0C, 0xA9, 0xFE, 0x64, 0x53, 0x69, 0x7A
)

function Invoke-Rc4 {
    param(
        [Parameter(Mandatory)] [byte[]] $Key,
        [Parameter(Mandatory)] [byte[]] $Data
    )

    $state = New-Object byte[] 256
    for ($i = 0; $i -lt 256; $i++) { $state[$i] = [byte]$i }

    $j = 0
    for ($i = 0; $i -lt 256; $i++) {
        $j = ($j + $state[$i] + $Key[$i % $Key.Length]) % 256
        $swap = $state[$i]; $state[$i] = $state[$j]; $state[$j] = $swap
    }

    $output = New-Object byte[] $Data.Length
    $i = 0
    $j = 0
    for ($k = 0; $k -lt $Data.Length; $k++) {
        $i = ($i + 1) % 256
        $j = ($j + $state[$i]) % 256
        $swap = $state[$i]; $state[$i] = $state[$j]; $state[$j] = $swap
        $output[$k] = $Data[$k] -bxor $state[($state[$i] + $state[$j]) % 256]
    }

    return ,$output
}

function Get-PaddedPassword {
    param([string] $Password)

    $bytes  = [System.Text.Encoding]::ASCII.GetBytes($Password)
    $result = New-Object byte[] 32
    $taken  = [Math]::Min(32, $bytes.Length)

    [Array]::Copy($bytes, 0, $result, 0, $taken)
    if ($taken -lt 32) {
        [Array]::Copy($passwordPad, 0, $result, $taken, 32 - $taken)
    }

    return ,$result
}

function Get-Md5 {
    param([byte[]] $Bytes)

    $md5 = [System.Security.Cryptography.MD5]::Create()
    try { return ,$md5.ComputeHash($Bytes) } finally { $md5.Dispose() }
}

function Join-Bytes {
    param([object[]] $Parts)

    $buffer = [System.IO.MemoryStream]::new()
    foreach ($part in $Parts) {
        $bytes = [byte[]]$part
        $buffer.Write($bytes, 0, $bytes.Length)
    }
    $result = $buffer.ToArray()
    $buffer.Dispose()
    return ,$result
}

function ConvertTo-HexString {
    param([byte[]] $Bytes)
    return (($Bytes | ForEach-Object { '{0:X2}' -f $_ }) -join '')
}

function New-LockedPdf {
    param(
        [Parameter(Mandatory)] [string] $Path,
        [Parameter(Mandatory)] [string] $UserPassword,
        [int] $Width  = 595,
        [int] $Height = 842
    )

    $keyLength  = 5                      # R=2 は 40bit 固定
    $permissions = -1                    # すべて許可。開くには利用者パスワードが要る。
    # ID は本来ファイル内容から導出するが、決定的な出力にしたいので固定値を使う。
    $documentId = [byte[]] @(
        0x55, 0x54, 0x53, 0x55, 0x53, 0x48, 0x49, 0x00,
        0x46, 0x49, 0x58, 0x54, 0x55, 0x52, 0x45, 0x01
    )

    $paddedUser = Get-PaddedPassword $UserPassword

    # Algorithm 3: 所有者パスワードは空なので利用者パスワードを流用する。
    $ownerDigest = Get-Md5 $paddedUser
    $ownerKey    = $ownerDigest[0..($keyLength - 1)]
    $ownerEntry  = Invoke-Rc4 -Key $ownerKey -Data $paddedUser

    # Algorithm 2: 暗号化キー。P は 4 バイトのリトルエンディアン符号付き整数として混ぜる。
    $permissionBytes = [System.BitConverter]::GetBytes([int]$permissions)
    $keySource       = Join-Bytes @($paddedUser, $ownerEntry, $permissionBytes, $documentId)
    $encryptionKey   = (Get-Md5 $keySource)[0..($keyLength - 1)]

    # Algorithm 4: R=2 の U はパディング文字列を暗号化キーで RC4 したもの。
    $userEntry = Invoke-Rc4 -Key $encryptionKey -Data $passwordPad

    # 各オブジェクトの鍵は 暗号化キー + オブジェクト番号(3B LE) + 世代番号(2B LE) の MD5。
    function Get-ObjectKey {
        param([int] $ObjectNumber, [int] $Generation = 0)

        $suffix = [byte[]] @(
            ($ObjectNumber -band 0xFF),
            (($ObjectNumber -shr 8) -band 0xFF),
            (($ObjectNumber -shr 16) -band 0xFF),
            ($Generation -band 0xFF),
            (($Generation -shr 8) -band 0xFF)
        )
        $digest = Get-Md5 (Join-Bytes @($encryptionKey, $suffix))
        $take   = [Math]::Min($encryptionKey.Length + 5, 16)
        return ,$digest[0..($take - 1)]
    }

    $content        = New-PageContent -Width $Width -Height $Height -PageNumber 1
    $contentPlain   = $encoding.GetBytes($content)
    $contentCipher  = Invoke-Rc4 -Key (Get-ObjectKey -ObjectNumber 4) -Data $contentPlain

    $stream  = [System.IO.MemoryStream]::new()
    $offsets = [System.Collections.Generic.List[int]]::new()

    function Write-Ascii {
        param([string] $Text)
        $bytes = $encoding.GetBytes($Text)
        $stream.Write($bytes, 0, $bytes.Length)
    }

    Write-Ascii "%PDF-1.7`n"
    $stream.Write([byte[]]@(0x25, 0xE2, 0xE3, 0xCF, 0xD3, 0x0A), 0, 6)

    $offsets.Add([int]$stream.Position)
    Write-Ascii "1 0 obj`n<< /Type /Catalog /Pages 2 0 R >>`nendobj`n"

    $offsets.Add([int]$stream.Position)
    Write-Ascii "2 0 obj`n<< /Type /Pages /Kids [3 0 R] /Count 1 >>`nendobj`n"

    $offsets.Add([int]$stream.Position)
    Write-Ascii ("3 0 obj`n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 {0} {1}] /Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>`nendobj`n" -f $Width, $Height)

    # 内容ストリームだけが暗号化対象。文字列オブジェクトはこの PDF には無い。
    $offsets.Add([int]$stream.Position)
    Write-Ascii ("4 0 obj`n<< /Length {0} >>`nstream`n" -f $contentCipher.Length)
    $stream.Write($contentCipher, 0, $contentCipher.Length)
    Write-Ascii "endstream`nendobj`n"

    $offsets.Add([int]$stream.Position)
    Write-Ascii "5 0 obj`n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>`nendobj`n"

    # 暗号化辞書の中の O / U は暗号化しない。
    $offsets.Add([int]$stream.Position)
    Write-Ascii ("6 0 obj`n<< /Filter /Standard /V 1 /R 2 /O <{0}> /U <{1}> /P {2} >>`nendobj`n" -f `
        (ConvertTo-HexString $ownerEntry), (ConvertTo-HexString $userEntry), $permissions)

    $xrefOffset = [int]$stream.Position
    Write-Ascii "xref`n0 7`n"
    Write-Ascii "0000000000 65535 f `n"
    foreach ($offset in $offsets) {
        Write-Ascii ('{0:D10} 00000 n {1}' -f $offset, "`n")
    }

    $idHex = ConvertTo-HexString $documentId
    Write-Ascii ("trailer`n<< /Size 7 /Root 1 0 R /Encrypt 6 0 R /ID [<{0}> <{0}>] >>`nstartxref`n{1}`n%%EOF`n" -f $idHex, $xrefOffset)

    [System.IO.File]::WriteAllBytes($Path, $stream.ToArray())
    $stream.Dispose()

    Write-Host ('生成: {0} (1 ページ, パスワード {1}, {2} バイト)' -f (Split-Path -Leaf $Path), $UserPassword, (Get-Item $Path).Length)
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

New-LockedPdf -Path (Join-Path $OutputDirectory 'locked.pdf') -UserPassword 'test1234'

Write-Host ('出力先: {0}' -f (Resolve-Path $OutputDirectory))
