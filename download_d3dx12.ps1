$base = 'https://raw.githubusercontent.com/microsoft/DirectX-Headers/main/include/directx'
$outDir = Join-Path $PSScriptRoot 'src\main\cpp\fidelityfx-official\include\FidelityFX\host\backends\dx12'
$files = @('d3d12.h','d3dx12_barriers.h','d3dx12_core.h','d3dx12_default.h',
           'd3dx12_pipeline_state_stream.h','d3dx12_render_pass.h',
           'd3dx12_resource_helpers.h','d3dx12_root_signature.h',
           'd3dx12_property_format_table.h','d3dx12_state_object.h',
           'd3dx12_check_feature_support.h')

foreach ($f in $files) {
    $url = "$base/$f"
    $out = Join-Path $outDir $f
    Write-Host "Downloading: $f"
    try {
        Invoke-WebRequest -Uri $url -OutFile $out -UseBasicParsing -TimeoutSec 30
        Write-Host "  Success: $(Get-Item $out).Length bytes"
    } catch {
        Write-Host "  Failed: $_"
    }
}
Write-Host "Done"
