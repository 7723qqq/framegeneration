$file = Join-Path $PSScriptRoot 'src\main\cpp\fsr_jni_impl.cpp'
$content = Get-Content $file -Raw

$patterns = @(
    @{ Old = 'FSR4InitParams'; New = '//FSR4InitParams (removed)' },
    @{ Old = 'FSR4DispatchParams'; New = '//FSR4DispatchParams (removed)' },
    @{ Old = 'FSR4ErrorCode'; New = '//FSR4ErrorCode (removed)' },
    @{ Old = 'FSR4_CreateContext'; New = '//FSR4_CreateContext (removed)' },
    @{ Old = 'FSR4_DestroyContext'; New = '//FSR4_DestroyContext (removed)' },
    @{ Old = 'FSR4_Dispatch'; New = '//FSR4_Dispatch (removed)' },
    @{ Old = 'FSR4_IsMLAccelerationSupported'; New = '//FSR4_IsMLAccelerationSupported (removed)' },
    @{ Old = 'g_fsr4Context'; New = '/*g_fsr4Context*/ nullptr' }
)

foreach ($p in $patterns) {
    $content = $content -replace [regex]::Escape($p.Old), $p.New
}

Set-Content -Path $file -Value $content -NoNewline
Write-Host "Done"
