<#
.SYNOPSIS
Build and test libriichi (C++20 + CMake + Ninja + MSVC) on Windows.

.EXAMPLE
.\scripts\build.ps1
.\scripts\build.ps1 -BuildTools "C:\BuildTools" -Python ".venv\Scripts\python.exe" -Wheel
#>
param(
    [string]$BuildTools = "",
    [string]$Python = "",
    [string]$Config = "Release",
    [switch]$Wheel,
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"

function Resolve-BuildToolsPath([string]$Explicit) {
    if ($Explicit) { return $Explicit }
    if ($env:LIBRIICHI_BUILD_TOOLS) { return $env:LIBRIICHI_BUILD_TOOLS }
    if ($env:VS_BUILD_TOOLS) { return $env:VS_BUILD_TOOLS }

    $VsWhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $VsWhere) {
        $Found = & $VsWhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
        if ($Found) {
            return ($Found | Select-Object -First 1).Trim()
        }
    }

    foreach ($Candidate in @(
        "C:\BuildTools",
        "C:\Program Files\Microsoft Visual Studio\2022\BuildTools",
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
    )) {
        if (Test-Path (Join-Path $Candidate "VC\Auxiliary\Build\vcvars64.bat")) {
            return $Candidate
        }
    }

    throw "Visual Studio Build Tools not found. Pass -BuildTools <path> or set VS_BUILD_TOOLS."
}

function Resolve-ToolPath([string]$Preferred, [string]$CommandName) {
    if (Test-Path $Preferred) { return $Preferred }
    $Cmd = Get-Command $CommandName -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($Cmd) { return $Cmd.Source }
    throw "$CommandName not found at $Preferred or on PATH."
}

$Root = Split-Path -Parent $PSScriptRoot
$BuildTools = Resolve-BuildToolsPath $BuildTools

if (-not $Python) {
    if ($env:PYTHON) {
        $Python = $env:PYTHON
    } else {
        $Python = "python"
    }
}

$Vcvars = Join-Path $BuildTools "VC\Auxiliary\Build\vcvars64.bat"
if (-not (Test-Path $Vcvars)) { throw "vcvars64.bat not found at $Vcvars" }

$Cmake = Resolve-ToolPath (Join-Path $BuildTools "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe") "cmake"
$Ctest = Resolve-ToolPath (Join-Path $BuildTools "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe") "ctest"
$Ninja = Resolve-ToolPath (Join-Path $BuildTools "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe") "ninja"

$BuildDir = Join-Path $Root "build\win-$Config"
$StageDir = Join-Path $Root "build\stage"

# Import MSVC x64 environment variables into this PowerShell process
$EnvOutput = cmd /c "`"$Vcvars`" >nul && set"
foreach ($Line in $EnvOutput) {
    if ($Line -match "^([^=]+)=(.*)$") {
        [System.Environment]::SetEnvironmentVariable($matches[1], $matches[2], "Process")
    }
}

$PyBase = & $Python -c "import sys; print(sys.base_prefix)"
if ($LASTEXITCODE -ne 0) { throw "Failed to query Python at $Python" }

Write-Host "==> Configuring CMake ($Config) with Ninja"
& $Cmake -S $Root -B $BuildDir -G Ninja `
    "-DCMAKE_MAKE_PROGRAM=$Ninja" `
    "-DCMAKE_BUILD_TYPE=$Config" `
    "-DPython3_EXECUTABLE=$Python" `
    "-DPython3_ROOT_DIR=$PyBase" `
    "-DLIBRIICHI_BUILD_TESTS=ON"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "==> Building C++ core, Python extension, and tests"
& $Cmake --build $BuildDir
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (-not $SkipTests) {
    Write-Host "==> Running C++ unit tests (ctest)"
    & $Ctest --test-dir $BuildDir --output-on-failure
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Write-Host "==> Staging package to $StageDir"
if (Test-Path $StageDir) { Remove-Item $StageDir -Recurse -Force }
& $Cmake --install $BuildDir --prefix $StageDir
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (-not $SkipTests) {
    Write-Host "==> Running Python API smoke tests"
    $env:PYTHONPATH = $StageDir
    & $Python -m unittest discover -s (Join-Path $Root "tests") -p "test_api.py" -v
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

if ($Wheel) {
    Write-Host "==> Building wheel into dist/"
    $DistDir = Join-Path $Root "dist"
    New-Item -ItemType Directory -Force -Path $DistDir | Out-Null
    & $Python -m pip wheel --no-build-isolation --no-deps -w $DistDir $Root
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Write-Host "Done. Staged package: $StageDir"
