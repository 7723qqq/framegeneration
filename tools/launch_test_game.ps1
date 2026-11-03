$ErrorActionPreference = "Stop"
$ver = "D:\mc\新建文件夹\versions\1.20.1-Forge_47.4.23"
$batBytes = [System.IO.File]::ReadAllBytes("$ver\_test_launch.bat")
$enc936 = [Text.Encoding]::GetEncoding(936)
$txt = $enc936.GetString($batBytes)
$javaLine = ($txt -split "`r`n" | Where-Object { $_ -like '"C:\Program Files*' })[0]
if (-not $javaLine) { Write-Output "NO_JAVA_LINE"; exit 2 }
$exe = "C:\Program Files\Eclipse Adoptium\jdk-17.0.20.8-hotspot\bin\java.exe"
$rest = $javaLine.Substring($javaLine.IndexOf('"', 1) + 2)
$args = @($rest -split ' ' | Where-Object { $_ -ne '' })
Write-Output "nargs=$($args.Count)"
$p = Start-Process -FilePath $exe -ArgumentList $args -WorkingDirectory $ver -PassThru -WindowStyle Minimized
Write-Output "game_pid=$($p.Id)"
$p.Id | Set-Content "C:\Users\Administrator\AppData\Local\Temp\opencode\game_pid.txt"
