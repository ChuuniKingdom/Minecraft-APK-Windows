# Deprecated stub. The MCEngine kit replaced the old setup.
# Kept only so old references still work: it just runs the tuner.
Write-Host 'Setup is now part of the MCEngine kit.'
& (Join-Path $PSScriptRoot 'MCEngine\Apply-Tuning.ps1')
