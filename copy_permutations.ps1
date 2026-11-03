$projRoot = $PSScriptRoot
$src = Join-Path $projRoot "src\main\cpp\fidelityfx-official\src\backends\shaders\vk"
$dst = Join-Path $projRoot "src\main\cpp\fidelityfx-official\src\backends\shared\blob_accessors"
$copied = 0
$files = Get-ChildItem "$src\ffx_fsr1_*_permutations.h","$src\ffx_fsr2_*_permutations.h","$src\ffx_spd_*_permutations.h"
foreach ($f in $files) {
    $name = $f.Name
    $destPath = Join-Path $dst $name
    if (-not (Test-Path $destPath)) {
        Copy-Item $f.FullName $destPath
        Write-Host ("  + {0}" -f $name)
        $copied++
    } else {
        Write-Host ("  = {0} (exists)" -f $name)
    }
}
Write-Host ("Copied {0} files." -f $copied)
