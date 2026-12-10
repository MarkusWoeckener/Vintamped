# Profile-guided clang-cl build of Vintamped (#66).
#
# 1. Instrumented build of bench_cpu_models (WDF_PGO=GENERATE) in <BuildDir>-gen.
# 2. Training: the bench runs every amp, pedal chain, event and full-drive scenario
#    at 48 and 96 kHz and writes .profraw files.
# 3. llvm-profdata merges them into <BuildDir>-gen/pgo/wdf.profdata.
# 4. Optimised build (WDF_PGO=USE) of the requested targets in <BuildDir>.
#    The default target Vintamped_All deploys the plugin after the build when deploy
#    folders are configured (VINTAMPED_DEPLOY_*, see AGENTS.md).
#
# Run from the repository root in PowerShell (Git Bash rewrites /O2 into a path):
#   powershell -ExecutionPolicy Bypass -File tools/pgo/build_pgo.ps1
#   powershell -ExecutionPolicy Bypass -File tools/pgo/build_pgo.ps1 -Targets bench_cpu_models
param(
    [string]$BuildDir = "build-pgo",
    [string[]]$Targets = @("Vintamped_All"),
    [string]$TrainSeconds = "2",
    [string[]]$ExtraCMakeArgs = @()
)
$ErrorActionPreference = "Stop"
$gen = "$BuildDir-gen"
$cmakeCommon = @("-G", "Visual Studio 17 2022", "-A", "x64", "-T", "ClangCL",
                 "-DBUILD_PLUGIN=ON", "-DCMAKE_CXX_FLAGS_RELEASE=/O2 /Ob2") + $ExtraCMakeArgs

function Invoke-Checked([string]$exe, [string[]]$argList) {
    & $exe @argList
    if ($LASTEXITCODE -ne 0) { throw "$exe failed with exit code $LASTEXITCODE" }
}

Write-Host "== 1/4 instrumented build ($gen)"
Invoke-Checked cmake (@("-S", ".", "-B", $gen) + $cmakeCommon + @("-DWDF_PGO=GENERATE"))
Invoke-Checked cmake @("--build", $gen, "--config", "Release", "--parallel", "--target", "bench_cpu_models")

Write-Host "== 2/4 training run"
$pgoDir = Join-Path (Resolve-Path $gen) "pgo"
if (Test-Path $pgoDir) { Remove-Item -Recurse -Force $pgoDir }
New-Item -ItemType Directory -Path $pgoDir | Out-Null
$env:LLVM_PROFILE_FILE = Join-Path $pgoDir "wdf-%p.profraw"
Invoke-Checked (Join-Path $gen "Release/bench_cpu_models.exe") @((Join-Path $pgoDir "train.json"), $TrainSeconds, "1", "48000,96000")
Remove-Item Env:LLVM_PROFILE_FILE

Write-Host "== 3/4 merge profile"
$compilerFile = Get-ChildItem -Path (Join-Path $gen "CMakeFiles") -Recurse -Filter CMakeCXXCompiler.cmake | Select-Object -First 1
$m = Select-String -Path $compilerFile.FullName -Pattern 'set\(CMAKE_CXX_COMPILER "([^"]+)"\)'
$clangDir = Split-Path $m.Matches[0].Groups[1].Value
$profdataExe = Join-Path $clangDir "llvm-profdata.exe"
$profile = Join-Path $pgoDir "wdf.profdata"
Invoke-Checked $profdataExe (@("merge", "-o", $profile) + (Get-ChildItem (Join-Path $pgoDir "*.profraw") | ForEach-Object { $_.FullName }))

Write-Host "== 4/4 optimised build ($BuildDir) with $profile"
Invoke-Checked cmake (@("-S", ".", "-B", $BuildDir) + $cmakeCommon + @("-DWDF_PGO=USE", "-DWDF_PGO_PROFILE=$profile"))
Invoke-Checked cmake (@("--build", $BuildDir, "--config", "Release", "--parallel", "--target") + $Targets)
Write-Host "PGO build done: $BuildDir (profile $profile)"
