# Build script for AGV Optimization Suite (C++20 + OpenMP)
# Run from repository root: .\scripts\build.ps1
$ErrorActionPreference = "Stop"

if (-not (Test-Path "bin")) {
    New-Item -ItemType Directory -Path "bin" | Out-Null
}

$coreTargets = @(
    "agv_solver",
    "alternating_flow_beam_sa",
    "ocba_ils_beam_v6",
    "dfs_bnb_solo",
    "export_dir_dataset"
)

foreach ($name in $coreTargets) {
    Write-Host "Building bin/$name.exe (core)..."
    g++ -O2 -fopenmp -std=c++20 -Isrc -Wall -Wextra -s -o "bin/$name.exe" "src/core/$name.cpp"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$expTargets = @(
    "exp_cost_ratio_dir_11_15",
    "exp_band_polish_11_15",
    "exp_bottleneck_cycle_lns",
    "exp_unified_pipeline_1_500",
    "leaderboard_polish_11_15"
)

foreach ($name in $expTargets) {
    Write-Host "Building bin/$name.exe (experiment)..."
    g++ -O2 -fopenmp -std=c++20 -Isrc -Wall -Wextra -s -o "bin/$name.exe" "experiments/kmj_scripts/$name.cpp"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Write-Host "Build completed successfully ($($coreTargets.Count + $expTargets.Count) targets)."
