$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

Write-Host "=== FSR3 vcxproj Hardcoded Path Fix Script ===" -ForegroundColor Cyan
Write-Host ""

$ProjectRoot = "C:\Users\34730\Desktop\framegeneration"
$OldPath = "C:\Users\34730\Desktop\framegeneration"
$vcxprojFiles = Get-ChildItem -Path "$ProjectRoot\src\main\cpp\fidelityfx-official" -Filter "*.vcxproj" -Recurse

Write-Host "Found $($vcxprojFiles.Count) vcxproj files to process" -ForegroundColor Yellow
Write-Host ""

$fixCount = 0
foreach ($file in $vcxprojFiles) {
    $content = Get-Content -Path $file.FullName -Raw -Encoding UTF8

    if ($content -match "C:\\Users\\34730\\Desktop\\framegeneration") {
        $newContent = $content -replace [regex]::Escape("C:\Users\34730\Desktop\framegeneration"), "`$(ProjectDir)..\..\..\..\.."

        if ($content -ne $newContent) {
            Set-Content -Path $file.FullName -Value $newContent -Encoding UTF8 -NoNewline
            Write-Host "Fixed: $($file.Name)" -ForegroundColor Green
            $fixCount++
        }
    }
}

Write-Host ""
Write-Host "=== Summary ===" -ForegroundColor Cyan
Write-Host "Files fixed: $fixCount" -ForegroundColor Yellow
Write-Host ""
Write-Host "Note: These files are CMake-generated. Consider modifying CMakeLists.txt" -ForegroundColor Yellow
Write-Host "to use relative paths instead of editing generated files." -ForegroundColor Yellow
