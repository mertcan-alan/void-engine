[CmdletBinding()]
param(
    [string]$PackageDirectory = (Join-Path $env:USERPROFILE 'Downloads'),
    [string]$Python = 'python',
    [ValidateRange(1, 64)][int]$Jobs = [Math]::Min(4, [Environment]::ProcessorCount),
    [ValidateSet('editor', 'template_debug', 'template_release')][string]$Target = 'editor',
    [ValidateSet('auto', 'none')][string]$Optimization = 'auto',
    [switch]$ConfigureOnly
)

$ErrorActionPreference = 'Stop'
$engineRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$toolRoot = Join-Path $engineRoot 'bin\void-tools'
$zipName = 'llvm-mingw-20260616-ucrt-x86_64.zip'
$toolchain = Join-Path $toolRoot 'llvm-mingw-20260616-ucrt-x86_64'
$compiler = Join-Path $toolchain 'bin\x86_64-w64-mingw32-clang++.exe'
$wheelName = 'scons-4.10.1-py3-none-any.whl'
$sconsDirectory = Join-Path $toolRoot 'scons'
$pythonPackageDirectory = Join-Path $toolRoot 'python-packages'

function Get-VerifiedPackage([string]$Name, [string]$Hash) {
    $package = Join-Path $PackageDirectory $Name
    if (!(Test-Path -LiteralPath $package -PathType Leaf)) {
        throw "Missing build package '$package'. Use -PackageDirectory if the offline packages are in another folder."
    }
    if ((Get-FileHash -LiteralPath $package -Algorithm SHA256).Hash -ne $Hash) {
        throw "The SHA-256 hash does not match the release for '$Name'."
    }
    return $package
}

if (!(Test-Path -LiteralPath (Join-Path $engineRoot 'thirdparty\luau\VM\include\lua.h'))) {
    throw 'The vendored Luau files are missing from thirdparty/luau.'
}

New-Item -ItemType Directory -Path $toolRoot -Force | Out-Null
if (!(Test-Path -LiteralPath (Join-Path $sconsDirectory 'SCons\__init__.py'))) {
    $wheel = Get-VerifiedPackage $wheelName 'bd9d1c52f908d874eba92a8c0c0a8dcf2ed9f3b88ab956d0fce1da479c4e7126'
    & $Python -m zipfile -e $wheel $sconsDirectory
    if ($LASTEXITCODE -ne 0) { throw 'SCons extraction failed.' }
}
if (!(Test-Path -LiteralPath $compiler)) {
    $zip = Get-VerifiedPackage $zipName 'b9b68a4d276e16fa25802aaba458e4638f64b3884c290aaccdc2d87083b6ca35'
    tar.exe -xf $zip -C $toolRoot
    if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $compiler)) {
        throw 'LLVM-MinGW extraction failed.'
    }
}

& $compiler --version | Out-Null
if ($LASTEXITCODE -ne 0) {
    throw "LLVM-MinGW could not start (exit code $LASTEXITCODE). Check the compiler diagnostic above."
}

Push-Location -LiteralPath $engineRoot
$previousPythonPath = $env:PYTHONPATH
$previousPythonUtf8 = $env:PYTHONUTF8
$previousPath = $env:PATH
try {
    $env:PYTHONPATH = "$sconsDirectory;$pythonPackageDirectory"
    if ($previousPythonPath) { $env:PYTHONPATH += ";$previousPythonPath" }
    $env:PYTHONUTF8 = '1'
    $env:PATH = (Join-Path $toolchain 'bin') + ";$previousPath"

    $compressionProbe = @'
try:
    import compression.zstd
except ImportError:
    try:
        from zstandard import ZstdCompressionParameters, ZstdCompressor
    except ImportError:
        raise SystemExit(1)
'@
    & $Python -c $compressionProbe
    if ($LASTEXITCODE -ne 0) {
        Write-Host 'Installing the Zstandard build dependency in bin/void-tools/python-packages...'
        & $Python -m pip install --disable-pip-version-check --no-index --only-binary=:all: --no-deps --find-links $PackageDirectory --target $pythonPackageDirectory 'zstandard==0.25.0'
        if ($LASTEXITCODE -ne 0) {
            throw "Installing zstandard failed. Put the compatible zstandard 0.25.0 wheel in '$PackageDirectory' and run this script again."
        }
        & $Python -c $compressionProbe
        if ($LASTEXITCODE -ne 0) { throw "Python could not import Zstandard from '$pythonPackageDirectory'." }
    }

    $sconsArgs = @(
        'platform=windows', "target=$Target", 'arch=x86_64', 'use_mingw=yes', 'use_llvm=yes',
        "mingw_prefix=$toolchain", 'd3d12=no', 'use_static_cpp=yes', 'module_luau_enabled=yes',
        "optimize=$Optimization", 'lto=none', 'debug_symbols=no', 'scu_build=yes', 'scu_limit=8', "-j$Jobs"
    )
    if ($ConfigureOnly) {
        $sconsArgs += 'compiledb=yes', 'compiledb_gen_only=yes'
    }
    & $Python -m SCons @sconsArgs
    if ($LASTEXITCODE -ne 0) { throw "Void $Target build failed (exit code $LASTEXITCODE)." }
    if ($ConfigureOnly) { return }

    $binaryStem = Join-Path $engineRoot "bin\void.windows.$Target.x86_64.llvm"
    $binary = "$binaryStem.exe"
    if (!(Test-Path -LiteralPath $binary -PathType Leaf)) {
        throw "SCons finished but the expected executable was not found at '$binary'."
    }

    if ($Target -eq 'editor') {
        $consoleBinary = "$binaryStem.console.exe"
        $sample = Join-Path $PSScriptRoot 'sample'
        $smokeLog = Join-Path $toolRoot 'workshop-smoke.log'
        & $consoleBinary --headless --path $sample --log-file $smokeLog --quit-after 12
        if ($LASTEXITCODE -ne 0) { throw "Void Workshop did not run successfully. See '$smokeLog'." }
        $smokeOutput = Get-Content -LiteralPath $smokeLog
        if ($smokeOutput -notcontains "VOID_SMOKE_READY`tWorkspace" -or $smokeOutput -notcontains 'VOID_SMOKE_PROCESS') {
            throw "Void Workshop did not complete both Luau callbacks. See '$smokeLog'."
        }

        $controllerLog = Join-Path $toolRoot 'character-controller-smoke.log'
        & $consoleBinary --headless --path $sample --scene 'res://character_controller.tscn' --fixed-fps 60 --quit-after 45 --log-file $controllerLog
        if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $controllerLog -PathType Leaf)) {
            throw "The character controller scene did not start. See '$controllerLog'."
        }
        if (Select-String -LiteralPath $controllerLog -Pattern '^ERROR: Luau ' -Quiet) {
            throw "The character controller reported a Luau error. See '$controllerLog'."
        }

        $output = Join-Path $engineRoot 'bin\Void'
        New-Item -ItemType Directory -Path $output -Force | Out-Null
        Copy-Item -LiteralPath $binary -Destination (Join-Path $output 'Void.exe') -Force
        Copy-Item -LiteralPath $consoleBinary -Destination (Join-Path $output 'Void.console.exe') -Force
        Copy-Item -LiteralPath 'LICENSE.txt' -Destination (Join-Path $output 'GODOT-LICENSE.txt') -Force
        Copy-Item -LiteralPath 'COPYRIGHT.txt' -Destination $output -Force
        Copy-Item -LiteralPath 'thirdparty\luau\LICENSE.txt' -Destination (Join-Path $output 'LUAU-LICENSE.txt') -Force
        Write-Output (Join-Path $output 'Void.exe')
    } else {
        Write-Output $binary
    }
} finally {
    $env:PYTHONPATH = $previousPythonPath
    $env:PYTHONUTF8 = $previousPythonUtf8
    $env:PATH = $previousPath
    Pop-Location
}
