$projRoot = $PSScriptRoot
$srcVk = Join-Path $projRoot "src\main\cpp\fidelityfx-official\src\backends\shaders\vk"
$dst = Join-Path $projRoot "src\main\cpp\fidelityfx-official\src\backends\shared\blob_accessors"
$copied = 0
# Copy all .h files that are NOT permutation headers (those are the individual shader blob stubs)
$allFiles = Get-ChildItem $srcVk -File -Filter "*.h" | Where-Object { $_.Name -notmatch "_permutations" }
foreach ($f in $allFiles) {
    $destPath = Join-Path $dst $f.Name
    if (-not (Test-Path $destPath)) {
        Copy-Item $f.FullName $destPath
        Write-Host ("  + {0}" -f $f.Name)
        $copied++
    } else {
        Write-Host ("  = {0} (exists)" -f $f.Name)
    }
}
Write-Host ("Copied $copied individual shader blob files.")
