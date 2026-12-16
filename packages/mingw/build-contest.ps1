# Build a clean Windows x64 staging area using static Qt 5 with TLS support.
# This script never copies a working profile, compiler installation or source archive.
[CmdletBinding()]
param(
    [string]$QtDir,
    [ValidateRange(1, 32)][int]$Jobs = 6,
    [switch]$NoSdcc
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
if (!$QtDir) {
    $QtDir = Join-Path $repo 'build/sdk/5.15.15+redpanda0/64-ucrt'
}
$QtDir = (Resolve-Path -LiteralPath $QtDir).Path
$network = Join-Path $QtDir 'include/QtNetwork/qtnetwork-config.h'
if (!(Test-Path -LiteralPath $network) -or
        !(Select-String -LiteralPath $network -Pattern '^#define QT_FEATURE_ssl 1$' -Quiet)) {
    throw 'Supply a static Qt 5 MinGW SDK with HTTPS support. See docs/contest-windows.md.'
}
$tree = if ($NoSdcc) { 'contest-minimal' } else { 'contest' }
$build = Join-Path $repo "build/$tree"
$stage = Join-Path $repo "build/$tree-install"
$savedPath = $env:Path
$savedQpa = $env:QT_QPA_PLATFORM
$savedFonts = $env:QT_QPA_FONTDIR
$savedLogging = $env:QT_FORCE_STDERR_LOGGING
try {
    $env:Path = "$QtDir\bin;$repo\build\sdk\bin\cmake\data\bin;$repo\build\sdk\bin\bin;$savedPath"
    $env:QT_QPA_PLATFORM = 'offscreen'
    $env:QT_QPA_FONTDIR = "$env:SystemRoot\Fonts"
    $env:QT_FORCE_STDERR_LOGGING = '1'
    $sdcc = if ($NoSdcc) { 'OFF' } else { 'ON' }
    $options = @('-S', $repo, '-B', $build, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
        "-DCMAKE_PREFIX_PATH=$QtDir", '-DFORCE_QT5=ON', '-DPORTABLE_CONFIG=oui',
        '-DCMAKE_EXE_LINKER_FLAGS=-static', '-DCMAKE_CXX_FLAGS_RELEASE=-O2 -DNDEBUG',
        "-DCMAKE_INSTALL_PREFIX=$stage", "-DSDCC=$sdcc")
    & cmake.exe @options
    if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
    & cmake.exe --build $build --parallel $Jobs --target RedPandaIDE all-test-targets consolepauser
    if ($LASTEXITCODE) { throw 'Build failed.' }
    & ctest.exe --test-dir $build --output-on-failure --timeout 120
    if ($LASTEXITCODE) { throw 'Test failures. The staging area was not updated.' }
    & cmake.exe --install $build --prefix $stage --strip
    if ($LASTEXITCODE) { throw 'Installation failed.' }
    Write-Output "Staged in $stage"
} finally {
    $env:Path = $savedPath
    $env:QT_QPA_PLATFORM = $savedQpa
    $env:QT_QPA_FONTDIR = $savedFonts
    $env:QT_FORCE_STDERR_LOGGING = $savedLogging
}
