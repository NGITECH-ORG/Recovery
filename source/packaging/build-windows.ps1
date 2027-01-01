[CmdletBinding()]
param(
  [ValidateSet('Release','Debug')][string]$Configuration = 'Release',
  [switch]$SkipTests,
  [switch]$Installer,
  [string]$InnoSetupCompiler
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Dist = Join-Path $Root 'dist'
$Version = (Get-Content -LiteralPath (Join-Path $Root 'VERSION.txt') -Raw).Trim()
if ($Version -notmatch '\A(\d+\.\d+\.\d+)(?:-[A-Za-z0-9.-]+)?\z') {
  throw 'VERSION.txt must contain a safe version number such as 0.3.0-preview.'
}
$NumericVersion = $Matches[1] + '.0'
if ($Installer -and ($Configuration -ne 'Release' -or $SkipTests)) {
  throw 'Installer builds require the Release configuration and successful tests.'
}
$Label = $Version
if ($Configuration -eq 'Debug') { $Label += '-debug' }
if ($SkipTests) { $Label += '-untested' }
$PortableBase = "NGITECH-Recovery-$Label-win-x64"
$InstallerBase = "NGITECH-Recovery-$Label-setup-win-x64"
$ReleaseBase = $PortableBase
function Find-InnoSetup {
  if ($InnoSetupCompiler) {
    if (-not (Test-Path -LiteralPath $InnoSetupCompiler -PathType Leaf)) {
      throw 'The specified Inno Setup compiler does not exist.'
    }
    return (Resolve-Path -LiteralPath $InnoSetupCompiler).Path
  }
  $PathCommand = Get-Command ISCC.exe -CommandType Application -ErrorAction SilentlyContinue
  if ($PathCommand) { return (@($PathCommand)[0]).Source }
  foreach ($Base in @(${env:ProgramFiles(x86)}, $env:ProgramFiles, (Join-Path $env:LOCALAPPDATA 'Programs'), $env:LOCALAPPDATA)) {
    if (-not $Base) { continue }
    foreach ($Folder in @('Inno Setup 6','Inno Setup 7')) {
      $Candidate = Join-Path (Join-Path $Base $Folder) 'ISCC.exe'
      if (Test-Path -LiteralPath $Candidate -PathType Leaf) { return $Candidate }
    }
  }
  throw 'Inno Setup 6.3+ required for -Installer. Install it from https://jrsoftware.org/inno-setup/downloads or pass -InnoSetupCompiler <ISCC.exe>. Run without -Installer for a portable ZIP only.'
}
$ISCC = $null
if ($Installer) { $ISCC = Find-InnoSetup }

function Invoke-CheckedProgram([string]$Exe, [string[]]$Arguments) {
  & $Exe @Arguments
  if ($LASTEXITCODE -ne 0) { throw "$Exe failed (exit code $LASTEXITCODE)" }
}
if (-not (Get-Command cmake.exe -ErrorAction SilentlyContinue)) {
  throw 'CMake required. Install Visual Studio 2022/2026 Build Tools with Desktop development with C++ and CMake tools.'
}

# Prefer the exact VS instance that initialized this Developer Command Prompt.
# This matters when Build Tools and a separate Insiders installation coexist.
$Instance = $null
$Major = 0
if ($env:VSINSTALLDIR -and $env:VisualStudioVersion -match '^(17|18)(?:\.|$)') {
  $Instance = $env:VSINSTALLDIR.TrimEnd([char[]]'\/')
  $Major = [int]$Matches[1]
} else {
  # A regular PowerShell window may not have a VS environment loaded.
  $VsWhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
  if (-not (Test-Path -LiteralPath $VsWhere -PathType Leaf)) {
    throw 'Visual Studio not detected. Run build-windows.cmd in a VS 2022 or 2026 Developer Command Prompt.'
  }
  $FoundJson = & $VsWhere -latest -products '*' -prerelease -version '[17.0,19.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -format json
  if ($LASTEXITCODE -ne 0) { throw 'vswhere failed.' }
  $Found = @(($FoundJson -join "`n") | ConvertFrom-Json)
  if ($Found.Count -eq 0 -or -not $Found[0]) {
    throw 'No VS 2022/2026 instance with MSVC C++ x64/x86 tools was found.'
  }
  $Instance = ([string]$Found[0].installationPath).TrimEnd([char[]]'\/')
  if ($Found[0].installationVersion -notmatch '^(17|18)(?:\.|$)') { throw 'Unsupported Visual Studio version.' }
  $Major = [int]($Found[0].installationVersion.Split('.')[0])
}
if (-not $Instance -or -not (Test-Path -LiteralPath (Join-Path $Instance 'VC\Tools\MSVC') -PathType Container)) {
  throw "MSVC tools not found in selected Visual Studio instance: $Instance. Install the Desktop development with C++ workload."
}
switch ($Major) {
  17 { $Generator = 'Visual Studio 17 2022'; $Toolset = 'v143'; $MinimumCMake = [version]'3.21' }
  18 { $Generator = 'Visual Studio 18 2026'; $Toolset = 'v145'; $MinimumCMake = [version]'4.2' }
  default { throw "Unsupported Visual Studio major version: $Major" }
}
$VersionOutput = (& cmake.exe --version | Out-String)
if ($LASTEXITCODE -ne 0) { throw 'cmake --version failed.' }
if ($VersionOutput -match '(?m)^cmake version (\d+\.\d+(?:\.\d+)?)') {
  $CMakeVersion = [version]$Matches[1]
} else { throw 'Cannot determine CMake version.' }
if ($CMakeVersion -lt $MinimumCMake) {
  throw "CMake $MinimumCMake or newer is required for $Generator. Found $CMakeVersion."
}
$Generators = (& cmake.exe --help | Out-String)
if ($LASTEXITCODE -ne 0 -or $Generators -notmatch ([regex]::Escape($Generator))) {
  throw "Installed CMake does not support generator: $Generator. Update CMake."
}

# Keep the old v143 build directory intact; never reuse it for VS 2026.
$Build = Join-Path $Root "build-windows-x64-vs$Major"
$ConfigureArgs = @('-S',$Root,'-B',$Build,'-G',$Generator,'-A','x64','-T',$Toolset,"-DCMAKE_GENERATOR_INSTANCE:STRING=$Instance",'-DBUILD_TESTING=ON')
# CMake 3.24+ can reset its own generated cache safely when switching VS instances.
if ($CMakeVersion -ge [version]'3.24') { $ConfigureArgs += '--fresh' }
Write-Host "Visual Studio: $Instance" -ForegroundColor Cyan
Write-Host "Generator: $Generator | Toolset: $Toolset | CMake: $CMakeVersion | Target: x64" -ForegroundColor Cyan
Write-Host "Build directory: $Build" -ForegroundColor Cyan
Invoke-CheckedProgram 'cmake.exe' $ConfigureArgs
Invoke-CheckedProgram 'cmake.exe' @('--build',$Build,'--config',$Configuration,'--parallel')
if (-not $SkipTests) { Invoke-CheckedProgram 'ctest.exe' @('--test-dir',$Build,'-C',$Configuration,'--output-on-failure') }
# Always package into a new workspace: never delete or overwrite an earlier release.
New-Item -ItemType Directory -Force -Path $Dist | Out-Null
$Work = Join-Path $Build ('ngi-package-' + [guid]::NewGuid().ToString('N'))
$Package = Join-Path $Work 'portable'
$Release = Join-Path $Work 'distribution'
New-Item -ItemType Directory -Path $Work | Out-Null
New-Item -ItemType Directory -Path $Package,$Release | Out-Null
$FinalRelease = Join-Path $Dist $ReleaseBase
if (Test-Path -LiteralPath $FinalRelease) {
  $Suffix = (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + [guid]::NewGuid().ToString('N').Substring(0,8)
  $FinalRelease = Join-Path $Dist "$ReleaseBase-$Suffix"
}

# Use only the documents that accompany the Windows application.
$DocPaths = @(
  'README.md',
  'README.pl.md',
  'SECURITY.md',
  'RELEASE-NOTES.md',
  'docs\WINDOWS.md',
  'docs\WINDOWS.pl.md',
  'docs\LIMITATIONS.md',
  'docs\LIMITATIONS.pl.md',
  'THIRD_PARTY_NOTICES.md',
  'tests\FIXTURE.md'
)
function Copy-ApplicationDocument([string]$RelativePath, [string]$DestinationRoot) {
  $SourceFile = Join-Path $Root $RelativePath
  if (-not (Test-Path -LiteralPath $SourceFile -PathType Leaf)) {
    throw "Required document not found: $SourceFile"
  }
  $DestinationFile = Join-Path $DestinationRoot $RelativePath
  New-Item -ItemType Directory -Force -Path (Split-Path -Parent $DestinationFile) | Out-Null
  Copy-Item -LiteralPath $SourceFile -Destination $DestinationFile
}
Invoke-CheckedProgram 'cmake.exe' @('--install',$Build,'--config',$Configuration,'--prefix',$Package)
foreach ($Document in $DocPaths) {
  Copy-ApplicationDocument $Document $Package
  Copy-ApplicationDocument $Document $Release
}
New-Item -ItemType Directory -Path (Join-Path $Package 'fixtures') | Out-Null
Invoke-CheckedProgram (Join-Path $Build "$Configuration\ngi-tests.exe") @('--fixture',(Join-Path $Package 'fixtures\synthetic-mft.raw'))

function Write-SHA256Manifest([string[]]$Files, [string]$Path) {
  $Sums = foreach ($File in $Files) {
    '{0}  {1}' -f (Get-FileHash -Algorithm SHA256 -LiteralPath $File).Hash.ToLowerInvariant(),(Split-Path -Leaf $File)
  }
  $Sums | Set-Content -Encoding ASCII -LiteralPath $Path
}
# Fail closed if a CMake install rule or future script adds an unexpected file.
function Confirm-Payload([string]$Directory, [string[]]$Expected) {
  $Actual = @(Get-ChildItem -LiteralPath $Directory -Recurse -File -Force |
    ForEach-Object { $_.FullName.Substring($Directory.Length + 1) })
  $Difference = @(Compare-Object -ReferenceObject $Expected -DifferenceObject $Actual)
  if ($Difference.Count -gt 0) {
    $Details = ($Difference | Format-Table -AutoSize | Out-String)
    throw "Package contents do not match the file list: $Directory`n$Details"
  }
}
$Gui = Join-Path $Package 'NGITECH-Recovery.exe'
$Cli = Join-Path $Package 'ngi-recovery.exe'
Write-SHA256Manifest @($Gui,$Cli) (Join-Path $Package 'SHA256SUMS.txt')
Confirm-Payload $Package ($DocPaths + @('NGITECH-Recovery.exe','ngi-recovery.exe','SHA256SUMS.txt','fixtures\synthetic-mft.raw'))
$Zip = Join-Path $Release "$PortableBase.zip"
Compress-Archive -Path (Join-Path $Package '*') -DestinationPath $Zip
$Assets = @($Zip)
if ($Installer) {
  $Setup = Join-Path $Release "$InstallerBase.exe"
  Invoke-CheckedProgram $ISCC @("/DAppVersion=$Version","/DNumericVersion=$NumericVersion",
    "/DPackageDir=$Package","/DReleaseDir=$Release","/DSetupFileBase=$InstallerBase",
    (Join-Path $PSScriptRoot 'recovery-setup.iss'))
  if (-not (Test-Path -LiteralPath $Setup -PathType Leaf)) { throw "Installer was not generated: $Setup" }
  $Assets += $Setup
}
Write-SHA256Manifest $Assets (Join-Path $Release 'SHA256SUMS.txt')
Confirm-Payload $Release ($DocPaths + @($Assets | ForEach-Object { Split-Path -Leaf $_ }) + @('SHA256SUMS.txt'))
# Move only completed packages to the output directory.
if (Test-Path -LiteralPath $FinalRelease) { throw "Release folder already exists: $FinalRelease" }
[System.IO.Directory]::Move($Release, $FinalRelease)
Remove-Item -LiteralPath $Work -Recurse -Force
Write-Host "Windows packages: $FinalRelease" -ForegroundColor Green
Get-Content -LiteralPath (Join-Path $FinalRelease 'SHA256SUMS.txt')
if (-not $Installer) {
  Write-Host 'For a graphical PL/EN installer, run build-windows.cmd -Installer (Inno Setup 6.3+).' -ForegroundColor Cyan
}
