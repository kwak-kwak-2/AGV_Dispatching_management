# Verify final KMJ CSV solutions using the official Node.js reference evaluator
# Run from repository root: .\tests\verify_results.ps1
param(
    [int]$FirstSeed = 11,
    [int]$Count = 5,
    [ValidateSet("robust", "leaderboard")]
    [string]$Set = "leaderboard"
)

$ErrorActionPreference = "Stop"

foreach ($c in 1..5) {
    if ($Set -eq "robust") {
        $csv = "experiments/kmj_results/robust_v6_ans/ans_c$c.csv"
    } else {
        $csv = "experiments/kmj_results/leaderboard_11_15/c$c.csv"
    }
    Write-Host "Evaluating Case $c ($csv, seeds $FirstSeed..$($FirstSeed+$Count-1))..."
    node simulator/score.cjs $c $csv $FirstSeed $Count --trace
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
