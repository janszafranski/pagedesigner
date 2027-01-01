# test-fonts.ps1 -- the fonts the test suite measures text with, for a Windows
# runner, and QT_QPA_FONTDIR pointed at them (JAN-1145).
#
# The suite runs offscreen, and on Windows Qt's offscreen plugin does not read
# C:\Windows\Fonts: it looks in Qt's own lib\fonts, which is empty, and finds no
# font at all. Every case that measures text then fails -- lines that do not
# wrap, frames that do not overflow, a preflight that says Noto Serif is missing.
#
# These are the families the Linux gate installs for the same reason
# (hints.yml: fonts-dejavu-core, fonts-noto-core, fonts-noto-mono), from their
# upstream releases: the hinted static TTFs, as Debian packages them.
#
#   ./packaging/windows/test-fonts.ps1 -Dir <directory>
param([Parameter(Mandatory)] [string] $Dir)
$ErrorActionPreference = 'Stop'

$noto = 'https://github.com/notofonts/latin-greek-cyrillic/releases/download'
$archives = @(
  @{ Url = "$noto/NotoSerif-v2.015/NotoSerif-v2.015.zip";       Pick = 'NotoSerif/hinted/ttf/NotoSerif-(Regular|Bold|Italic|BoldItalic)\.ttf$' },
  @{ Url = "$noto/NotoSans-v2.015/NotoSans-v2.015.zip";         Pick = 'NotoSans/hinted/ttf/NotoSans-(Regular|Bold|Italic|BoldItalic)\.ttf$' },
  @{ Url = "$noto/NotoSansMono-v2.015/NotoSansMono-v2.015.zip"; Pick = 'NotoSansMono/hinted/ttf/NotoSansMono-(Regular|Bold)\.ttf$' },
  @{ Url = 'https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/dejavu-fonts-ttf-2.37.zip';
     Pick = 'ttf/DejaVu(Sans|Serif|SansMono)(-Bold|-Oblique|-Italic|-BoldOblique|-BoldItalic)?\.ttf$' }
)

New-Item -ItemType Directory -Force $Dir | Out-Null
Add-Type -AssemblyName System.IO.Compression.FileSystem
foreach ($a in $archives) {
  $zip = Join-Path $env:RUNNER_TEMP ([IO.Path]::GetFileName($a.Url))
  Invoke-WebRequest -Uri $a.Url -OutFile $zip
  $archive = [IO.Compression.ZipFile]::OpenRead($zip)
  try {
    $picked = $archive.Entries | Where-Object { $_.FullName -match $a.Pick }
    if (-not $picked) { throw "nothing matched $($a.Pick) in $($a.Url)" }
    foreach ($e in $picked) {
      [IO.Compression.ZipFileExtensions]::ExtractToFile($e, (Join-Path $Dir $e.Name), $true)
    }
  } finally { $archive.Dispose() }
}
Get-ChildItem $Dir | Format-Table Name, Length
"QT_QPA_FONTDIR=$Dir" >> $env:GITHUB_ENV
