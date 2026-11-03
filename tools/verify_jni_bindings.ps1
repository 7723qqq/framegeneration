# =============================================================================
#  verify_jni_bindings.ps1
#  校验已编译 Java class 中声明的 native 方法，是否在目标 DLL 中导出了
#  JVM 可解析的 JNI 符号（裸名 / undecorated）。
#
#  判定规则（JNI 规范）：
#    短名 = "Java_" + mangle(类内部名) + "_" + mangle(方法名)
#    长名 = 短名 + "__" + mangle(描述符括号内的参数部分)
#    JVM 解析顺序：先短名，再长名。
#      - 非重载方法：短名或长名命中任一即算已绑定
#      - 重载方法  ：必须命中长名；短名存在反而是缺陷（两个重载会指向同一实现）
#
#  退出码：
#    0 = 完全干净
#    1 = 存在 MANGLED / MISSING（-WarnOnly 时降级为 0）
#    2 = 环境或输入问题（javap / dumpbin / 目录 / DLL 缺失）
#
#  用法：
#    pwsh -File tools\verify_jni_bindings.ps1
#    pwsh -File tools\verify_jni_bindings.ps1 -DllPath src\main\cpp\dist_native\fsr_native.dll
#    pwsh -File tools\verify_jni_bindings.ps1 -Json build\reports\jni\bindings.json -WarnOnly
# =============================================================================

[CmdletBinding()]
param(
    # 已编译 class 目录（权威真值来源；不要用 bin\main，那是陈旧产物）
    [string]$ClassDir,

    # 待校验的 DLL；默认取 FSR3Constants.NATIVE_LIBRARY_WINDOWS 指定的文件
    [string]$DllPath,

    # 可选：把结果写成 JSON，便于 CI 消费
    [string]$Json,

    # 可选：只警告不失败（渐进接入用）
    [switch]$WarnOnly,

    # 每个类最多打印多少条明细，超出部分会显式报告被截断的数量
    [int]$MaxDetailPerClass = 12
)

$ErrorActionPreference = 'Stop'

try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch { }

# 退出码常量
$EXIT_OK = 0
$EXIT_FAIL = 1
$EXIT_ENV = 2

# 脚本位于 <repo>\tools\ 之下，故父目录才是仓库根
$ScriptDir = $PSScriptRoot
$RepoRoot = Split-Path -Parent $ScriptDir

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "  JNI 绑定校验 (verify_jni_bindings)" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ""

# -----------------------------------------------------------------------------
# 工具函数
# -----------------------------------------------------------------------------

function Write-EnvError {
    param([string]$Message)
    Write-Host "[ENV ] $Message" -ForegroundColor Red
}

function Get-JavapPath {
    $cmd = Get-Command javap -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    if ($env:JAVA_HOME) {
        $candidate = Join-Path $env:JAVA_HOME 'bin\javap.exe'
        if (Test-Path $candidate) { return $candidate }
    }
    return $null
}

function Get-DumpbinPath {
    $cmd = Get-Command dumpbin.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $programRoots = @($env:ProgramFiles, ${env:ProgramFiles(x86)}) |
        Where-Object { $_ -and (Test-Path $_) } |
        Select-Object -Unique

    foreach ($root in $programRoots) {
        $pattern = Join-Path $root 'Microsoft Visual Studio\*\*\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe'
        $hit = Get-ChildItem -Path $pattern -ErrorAction SilentlyContinue |
            Sort-Object FullName -Descending |
            Select-Object -First 1
        if ($hit) { return $hit.FullName }
    }
    return $null
}

# JNI mangling：顺序敏感，必须逐字符一次遍历。
# 连续 -replace 会二次污染（'_'->'_1' 之后凭空多出 '_'）。
# '/' 先保留占位，最后统一转 '_'，以免与 '_0xxxx' 规则互相干扰。
function ConvertTo-JniMangled {
    param([string]$Text)
    $sb = New-Object System.Text.StringBuilder
    foreach ($ch in $Text.ToCharArray()) {
        if ($ch -ceq '_') { [void]$sb.Append('_1') }
        elseif ($ch -ceq ';') { [void]$sb.Append('_2') }
        elseif ($ch -ceq '[') { [void]$sb.Append('_3') }
        elseif ($ch -ceq '/') { [void]$sb.Append('/') }
        elseif ($ch -cmatch '[A-Za-z0-9]') { [void]$sb.Append($ch) }
        else { [void]$sb.Append('_0' + ([int]$ch).ToString('x4')) }
    }
    return $sb.ToString().Replace('/', '_')
}

function New-OrdinalSet {
    # JNI 符号名大小写敏感；PowerShell 默认比较不敏感，必须显式 Ordinal
    $set = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::Ordinal)
    return , $set
}

function Get-RepoRelativePath {
    param([string]$FullPath)
    if ($FullPath.StartsWith($RepoRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
        return $FullPath.Substring($RepoRoot.Length).TrimStart('\', '/')
    }
    return $FullPath
}

# -----------------------------------------------------------------------------
# 1. 解析参数与环境
# -----------------------------------------------------------------------------

if (-not $ClassDir) {
    $ClassDir = Join-Path $RepoRoot 'build\classes\java\main'
}

if (-not $DllPath) {
    $nativeDir = Join-Path $RepoRoot 'src\main\resources\native\windows\x64'
    $preferred = Join-Path $nativeDir 'fsr3_vulkanmod.dll'   # FSR3Constants.NATIVE_LIBRARY_WINDOWS
    $fallback = Join-Path $nativeDir 'fsr_native.dll'
    if (Test-Path $preferred) {
        $DllPath = $preferred
    }
    elseif (Test-Path $fallback) {
        $DllPath = $fallback
        Write-Host "提示: 未找到 fsr3_vulkanmod.dll，回退到 fsr_native.dll" -ForegroundColor Yellow
    }
    else {
        $DllPath = $preferred
    }
}

if (-not (Test-Path $ClassDir)) {
    Write-EnvError "class 目录不存在: $ClassDir"
    Write-EnvError "请先执行 .\gradlew.bat build -PskipNative=true 生成已编译 class。"
    exit $EXIT_ENV
}
$ClassDir = (Resolve-Path $ClassDir).Path

$classFiles = @(Get-ChildItem -Path $ClassDir -Recurse -Filter '*.class' -File | Sort-Object FullName)
if ($classFiles.Count -eq 0) {
    Write-EnvError "class 目录为空（未找到任何 .class）: $ClassDir"
    exit $EXIT_ENV
}

if (-not (Test-Path $DllPath)) {
    Write-EnvError "DLL 不存在: $DllPath"
    Write-EnvError "请先执行 .\build_native.ps1 生成 native 库，或用 -DllPath 指定。"
    exit $EXIT_ENV
}
$DllPath = (Resolve-Path $DllPath).Path

$javap = Get-JavapPath
if (-not $javap) {
    Write-EnvError "javap 未找到。请设置 JAVA_HOME（需 JDK 17），或把 javap 放到 PATH。"
    exit $EXIT_ENV
}

$dumpbin = Get-DumpbinPath
if (-not $dumpbin) {
    Write-EnvError "dumpbin.exe 未找到。请安装 Visual Studio C++ 生成工具，或在 Developer 命令提示符中运行。"
    exit $EXIT_ENV
}

Write-Host "仓库根   : $RepoRoot" -ForegroundColor Gray
Write-Host "class 目录: $(Get-RepoRelativePath $ClassDir)  ($($classFiles.Count) 个 .class)" -ForegroundColor Gray
Write-Host "目标 DLL : $(Get-RepoRelativePath $DllPath)  ($([math]::Round((Get-Item $DllPath).Length / 1MB, 2)) MB)" -ForegroundColor Gray
Write-Host "javap    : $javap" -ForegroundColor Gray
Write-Host "dumpbin  : $dumpbin" -ForegroundColor Gray
Write-Host ""

# -----------------------------------------------------------------------------
# 2. javap 枚举 native 方法
# -----------------------------------------------------------------------------

function Get-NativeMethodRecords {
    param([string]$JavapExe, [System.IO.FileInfo[]]$Files)

    $records = New-Object System.Collections.Generic.List[object]
    $batchSize = 60   # 太大撞命令行 32KB 上限，太小则 JVM 启动开销爆炸

    for ($i = 0; $i -lt $Files.Count; $i += $batchSize) {
        $upper = [Math]::Min($i + $batchSize - 1, $Files.Count - 1)
        $slice = $Files[$i..$upper]
        # 注意：不要用 $args，那是自动变量
        $jargs = @('-s', '-p') + ($slice | ForEach-Object { $_.FullName })
        $out = & $JavapExe @jargs 2>$null

        $curClass = $null
        $pendingName = $null
        foreach ($line in $out) {
            # 类型声明行（顶格），例如: public final class com.a.B$C extends ... {
            if ($line -match '^\S' -and $line -notmatch '^Compiled from') {
                $decl = ($line -replace '<[^>]*>', '')
                if ($decl -match '\b(?:class|interface)\s+([A-Za-z0-9_.$]+)') {
                    $curClass = $Matches[1].Replace('.', '/')
                }
                $pendingName = $null
                continue
            }
            # descriptor 行属于紧邻的上一个成员；字段也有 descriptor，
            # 因此只有上一行被判定为 native 方法时才消费它。
            if ($line -match '^\s+descriptor:\s*(\S+)\s*$') {
                if ($pendingName) {
                    $records.Add([pscustomobject]@{
                            Class      = $curClass
                            Method     = $pendingName
                            Descriptor = $Matches[1]
                        })
                    $pendingName = $null
                }
                continue
            }
            # 方法行必须含 '('，且修饰符里存在独立 token 'native'。
            # 不能用 $line -match 'native'：方法名本身大量以 native 开头。
            $paren = $line.IndexOf('(')
            if ($paren -lt 0) { $pendingName = $null; continue }
            $tokens = ($line.Substring(0, $paren).Trim()) -split '\s+'
            if ($tokens.Count -lt 2) { $pendingName = $null; continue }
            if ($tokens[0..($tokens.Count - 2)] -contains 'native') {
                $pendingName = $tokens[$tokens.Count - 1]
            }
            else {
                $pendingName = $null
            }
        }
    }
    return , $records
}

Write-Host "[1/3] javap 枚举 native 方法..." -ForegroundColor Yellow
$records = Get-NativeMethodRecords -JavapExe $javap -Files $classFiles
if ($records.Count -eq 0) {
    Write-EnvError "未从 class 目录解析出任何 native 方法，javap 输出可能异常: $ClassDir"
    exit $EXIT_ENV
}

# Java 名字大小写敏感，Group-Object 默认不敏感 -> 必须 -CaseSensitive，
# 否则 getGLTimelineSemaphore / getGlTimelineSemaphore 会被误判成一组重载。
$groups = $records | Group-Object -CaseSensitive -Property { $_.Class + '#' + $_.Method }

$methods = New-Object System.Collections.Generic.List[object]
foreach ($g in $groups) {
    $isOverload = $g.Count -gt 1
    foreach ($r in $g.Group) {
        $short = 'Java_' + (ConvertTo-JniMangled $r.Class) + '_' + (ConvertTo-JniMangled $r.Method)
        $params = ''
        if ($r.Descriptor -match '^\(([^)]*)\)') { $params = $Matches[1] }
        # 长名只 mangle 括号内的参数，返回类型绝不参与；空参数时后缀就是 '__'
        $methods.Add([pscustomobject]@{
                Class      = $r.Class
                Method     = $r.Method
                Descriptor = $r.Descriptor
                ShortName  = $short
                LongName   = $short + '__' + (ConvertTo-JniMangled $params)
                Overloaded = $isOverload
            })
    }
}
$methods = @($methods | Sort-Object Class, Method, Descriptor)

$overloadGroupCount = @($groups | Where-Object { $_.Count -gt 1 }).Count
$classCount = @($methods | Select-Object -ExpandProperty Class -Unique).Count
Write-Host "      native 方法 $($methods.Count) 个，分布于 $classCount 个类；重载组 $overloadGroupCount 组 / $(@($methods | Where-Object { $_.Overloaded }).Count) 个方法" -ForegroundColor Gray

# -----------------------------------------------------------------------------
# 3. dumpbin 提取导出符号（裸名 / 修饰名）
# -----------------------------------------------------------------------------

function Get-DllExportName {
    param([string]$DumpbinExe, [string]$Dll)

    $lines = @(& $DumpbinExe /EXPORTS $Dll 2>&1 | ForEach-Object { [string]$_ })
    if ($LASTEXITCODE -ne 0) {
        throw "dumpbin /EXPORTS 失败 (exit=$LASTEXITCODE): $Dll"
    }

    # forwarder 导出没有 RVA 列，故 (?<rva>...) 必须可选
    $rowRx = '^\s{2,}(?<ord>\d+)\s+(?<hint>[0-9A-Fa-f]+)\s+(?:(?<rva>[0-9A-Fa-f]{8})\s+)?(?<name>\S+)(?<fwd>\s*=\s*\S+)?\s*$'

    $declared = -1
    $names = New-Object System.Collections.Generic.List[string]
    $inSection = $false
    foreach ($line in $lines) {
        # 注意: 'number of names' 的值是十进制（'characteristics'/'RVA' 才是十六进制）
        if ($declared -lt 0 -and $line -match '^\s+(\d+)\s+number of names\s*$') {
            $declared = [int]$Matches[1]
        }
        if (-not $inSection) {
            # 头部若干行（characteristics / number of functions / ordinal base）形态接近导出行，
            # 必须先裁剪到表头之后再开始匹配。
            if ($line -match '^\s+ordinal\s+hint\s+RVA\s+name') { $inSection = $true }
            continue
        }
        if ($line -match '^\s+Summary\s*$') { break }
        if (-not $line.Trim()) { continue }
        if ($line -match $rowRx) { $names.Add($Matches['name']) }
    }

    if ($names.Count -eq 0) {
        throw "未能从 dumpbin 输出解析出任何导出符号: $Dll"
    }
    if ($declared -ge 0 -and $declared -ne $names.Count) {
        Write-Host "      警告: 解析出 $($names.Count) 个符号，但 DLL 头部声明 number of names = $declared" -ForegroundColor Yellow
    }
    return , $names
}

Write-Host "[2/3] dumpbin 提取导出符号..." -ForegroundColor Yellow
try {
    $exportNames = Get-DllExportName -DumpbinExe $dumpbin -Dll $DllPath
}
catch {
    Write-EnvError $_.Exception.Message
    exit $EXIT_ENV
}

$bareSet = New-OrdinalSet          # JVM 真正能解析的集合
$demangledSet = New-OrdinalSet     # C++ 侧确实写了实现，但链接规范错（缺 extern "C"）
$decoratedMap = New-Object 'System.Collections.Generic.Dictionary[string,string]' ([System.StringComparer]::Ordinal)

# MSVC x64 全局函数修饰名：?name@@YA...@Z；不能按 '@' 简单切分（带命名空间时形态不同）
$demangleRx = '^\?(?<fn>[^@]+)@@YA'

foreach ($name in $exportNames) {
    if ($name.StartsWith('Java_', [System.StringComparison]::Ordinal)) {
        [void]$bareSet.Add($name)
    }
    elseif ($name -cmatch $demangleRx) {
        $plain = $Matches['fn']
        if ($plain.StartsWith('Java_', [System.StringComparison]::Ordinal)) {
            [void]$demangledSet.Add($plain)
            if (-not $decoratedMap.ContainsKey($plain)) { $decoratedMap[$plain] = $name }
        }
    }
}

Write-Host "      导出符号 $($exportNames.Count) 个：裸 Java_ $($bareSet.Count) 个，修饰 ?Java_ $($demangledSet.Count) 个" -ForegroundColor Gray

# -----------------------------------------------------------------------------
# 4. 逐方法判定
# -----------------------------------------------------------------------------

function Test-SymbolResolvable {
    param(
        [System.Collections.Generic.HashSet[string]]$Set,
        [string]$Short,
        [string]$Long,
        [bool]$IsOverload
    )
    # 重载方法必须命中长名：短名会让不同签名的重载指向同一实现
    if ($IsOverload) { return $Set.Contains($Long) }
    return ($Set.Contains($Short) -or $Set.Contains($Long))
}

Write-Host "[3/3] 逐方法判定绑定状态..." -ForegroundColor Yellow

$resultOk = New-Object System.Collections.Generic.List[object]
$resultMangled = New-Object System.Collections.Generic.List[object]
$resultMissing = New-Object System.Collections.Generic.List[object]
$resultShortClash = New-Object System.Collections.Generic.List[object]

foreach ($m in $methods) {
    $bareHit = Test-SymbolResolvable -Set $bareSet -Short $m.ShortName -Long $m.LongName -IsOverload $m.Overloaded
    $demHit = Test-SymbolResolvable -Set $demangledSet -Short $m.ShortName -Long $m.LongName -IsOverload $m.Overloaded

    # 重载方法的短名一旦被导出即为缺陷，独立记录（不参与 OK/MANGLED/MISSING 分类）
    if ($m.Overloaded -and ($bareSet.Contains($m.ShortName) -or $demangledSet.Contains($m.ShortName))) {
        $resultShortClash.Add($m)
    }

    if ($bareHit) {
        $resultOk.Add($m)
    }
    elseif ($demHit) {
        $key = if ($demangledSet.Contains($m.LongName)) { $m.LongName } else { $m.ShortName }
        $decorated = ''
        if ($decoratedMap.ContainsKey($key)) { $decorated = $decoratedMap[$key] }
        $resultMangled.Add([pscustomobject]@{
                Class      = $m.Class
                Method     = $m.Method
                Descriptor = $m.Descriptor
                ShortName  = $m.ShortName
                LongName   = $m.LongName
                Overloaded = $m.Overloaded
                Symbol     = $key
                Decorated  = $decorated
                SourceHint = ''
            })
    }
    else {
        $resultMissing.Add($m)
    }
}

# -----------------------------------------------------------------------------
# 5. 为 MANGLED 项补充 .cpp 定位提示（按需构建索引）
# -----------------------------------------------------------------------------

function Get-CppSymbolIndex {
    param([string]$CppRoot)
    $index = New-Object 'System.Collections.Generic.Dictionary[string,string]' ([System.StringComparer]::Ordinal)
    if (-not (Test-Path $CppRoot)) { return , $index }
    $srcFiles = Get-ChildItem -Path $CppRoot -Recurse -File -Include '*.cpp', '*.cc', '*.cxx' -ErrorAction SilentlyContinue
    foreach ($f in $srcFiles) {
        $text = [System.IO.File]::ReadAllText($f.FullName)
        if ($text.IndexOf('Java_', [System.StringComparison]::Ordinal) -lt 0) { continue }
        foreach ($hit in [regex]::Matches($text, 'Java_[A-Za-z0-9_]+')) {
            if (-not $index.ContainsKey($hit.Value)) {
                $index[$hit.Value] = Get-RepoRelativePath $f.FullName
            }
        }
    }
    return , $index
}

if ($resultMangled.Count -gt 0) {
    $cppIndex = Get-CppSymbolIndex -CppRoot (Join-Path $RepoRoot 'src\main\cpp')
    foreach ($item in $resultMangled) {
        if ($cppIndex.ContainsKey($item.Symbol)) { $item.SourceHint = $cppIndex[$item.Symbol] }
        elseif ($cppIndex.ContainsKey($item.ShortName)) { $item.SourceHint = $cppIndex[$item.ShortName] }
    }
}

# -----------------------------------------------------------------------------
# 6. 报告
# -----------------------------------------------------------------------------

function Write-DetailGroup {
    param(
        [System.Collections.Generic.List[object]]$Items,
        [string]$Tag,
        [string]$Color,
        [string]$Advice,
        [int]$Limit
    )
    if ($Items.Count -eq 0) { return 0 }

    Write-Host ""
    Write-Host "--- [$Tag] $($Items.Count) 个 :: $Advice ---" -ForegroundColor $Color

    $truncatedTotal = 0
    foreach ($g in ($Items | Group-Object -CaseSensitive -Property Class | Sort-Object Name)) {
        Write-Host "  $($g.Name)  ($($g.Count) 个)" -ForegroundColor $Color
        $shown = 0
        foreach ($item in ($g.Group | Sort-Object Method, Descriptor)) {
            if ($shown -ge $Limit) { break }
            $flag = if ($item.Overloaded) { ' [重载]' } else { '' }
            $line = "    $($item.Method)$($item.Descriptor)$flag"
            if ($item.PSObject.Properties.Name -contains 'SourceHint' -and $item.SourceHint) {
                $line += "  <- $($item.SourceHint)"
            }
            Write-Host $line
            $shown++
        }
        if ($g.Count -gt $shown) {
            $hidden = $g.Count - $shown
            $truncatedTotal += $hidden
            Write-Host "    ... 该类另有 $hidden 条 [$Tag] 未显示（共 $($g.Count) 条，用 -MaxDetailPerClass 提高上限或 -Json 导出全量）" -ForegroundColor DarkGray
        }
    }
    return $truncatedTotal
}

$total = $methods.Count
Write-Host ""
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "  摘要" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ("  总计     : {0,4} 个 native 方法（{1} 个类）" -f $total, $classCount)
Write-Host ("  [OK]     : {0,4} 个  已绑定（裸名可解析）" -f $resultOk.Count) -ForegroundColor Green
Write-Host ("  [MANGLED]: {0,4} 个  裸名缺失但修饰名存在 -> 缺 extern `"C`"" -f $resultMangled.Count) -ForegroundColor Yellow
Write-Host ("  [MISSING]: {0,4} 个  裸名与修饰名均不存在 -> C++ 侧无实现" -f $resultMissing.Count) -ForegroundColor Red
Write-Host ("  [WARN]   : {0,4} 个  重载方法的短名被导出（会让不同签名指向同一实现）" -f $resultShortClash.Count) -ForegroundColor Magenta

$truncated = 0
$truncated += Write-DetailGroup -Items $resultMissing -Tag 'MISSING' -Color 'Red' `
    -Advice 'C++ 侧无实现：裸名与修饰名在 DLL 导出表中均不存在，运行期必然 UnsatisfiedLinkError' -Limit $MaxDetailPerClass
$truncated += Write-DetailGroup -Items $resultMangled -Tag 'MANGLED' -Color 'Yellow' `
    -Advice '缺 extern "C"：实现已编译进 DLL，但导出成了 C++ 修饰名 ?Java_...@@YA...@Z，JVM 无法解析（<- 为疑似定义文件）' -Limit $MaxDetailPerClass

if ($resultShortClash.Count -gt 0) {
    Write-Host ""
    Write-Host "--- [WARN] $($resultShortClash.Count) 个 :: 重载方法的短名被导出，JVM 会优先命中短名，导致多个签名共用一份实现 ---" -ForegroundColor Magenta
    $shown = 0
    foreach ($item in ($resultShortClash | Sort-Object Class, Method, Descriptor)) {
        if ($shown -ge $MaxDetailPerClass) { break }
        Write-Host "    $($item.Class)#$($item.Method)$($item.Descriptor)  短名=$($item.ShortName)"
        $shown++
    }
    if ($resultShortClash.Count -gt $shown) {
        $hidden = $resultShortClash.Count - $shown
        $truncated += $hidden
        Write-Host "    ... 另有 $hidden 条 [WARN] 未显示（共 $($resultShortClash.Count) 条）" -ForegroundColor DarkGray
    }
}

if ($truncated -gt 0) {
    Write-Host ""
    Write-Host "注意: 本次共有 $truncated 条明细因每类上限 $MaxDetailPerClass 被截断，未在上方显示。" -ForegroundColor DarkYellow
}

# -----------------------------------------------------------------------------
# 7. JSON 输出
# -----------------------------------------------------------------------------

if ($Json) {
    $jsonDir = Split-Path -Parent $Json
    if ($jsonDir -and -not (Test-Path $jsonDir)) {
        New-Item -ItemType Directory -Path $jsonDir -Force | Out-Null
    }
    $payload = [ordered]@{
        classDir       = Get-RepoRelativePath $ClassDir
        dll            = Get-RepoRelativePath $DllPath
        totalMethods   = $total
        classCount     = $classCount
        overloadGroups = $overloadGroupCount
        exportTotal    = $exportNames.Count
        exportBare     = $bareSet.Count
        exportMangled  = $demangledSet.Count
        okCount        = $resultOk.Count
        mangledCount   = $resultMangled.Count
        missingCount   = $resultMissing.Count
        warnCount      = $resultShortClash.Count
        truncated      = $truncated
        mangled        = @($resultMangled | Select-Object Class, Method, Descriptor, Overloaded, Symbol, Decorated, SourceHint)
        missing        = @($resultMissing | Select-Object Class, Method, Descriptor, ShortName, LongName, Overloaded)
        overloadShortNameExported = @($resultShortClash | Select-Object Class, Method, Descriptor, ShortName)
    }
    $payload | ConvertTo-Json -Depth 6 | Set-Content -Path $Json -Encoding UTF8
    Write-Host ""
    Write-Host "JSON 已写入: $(Get-RepoRelativePath ((Resolve-Path $Json).Path))" -ForegroundColor Cyan
}

# -----------------------------------------------------------------------------
# 8. 退出码
# -----------------------------------------------------------------------------

$failCount = $resultMangled.Count + $resultMissing.Count
Write-Host ""
if ($failCount -eq 0) {
    Write-Host "校验通过: 全部 $total 个 native 方法均已正确绑定。" -ForegroundColor Green
    exit $EXIT_OK
}

if ($WarnOnly) {
    Write-Host "校验失败 $failCount 项，但 -WarnOnly 已启用，退出码降级为 0。" -ForegroundColor Yellow
    exit $EXIT_OK
}

Write-Host "校验失败: $failCount 个 native 方法无法被 JVM 解析（MANGLED $($resultMangled.Count) + MISSING $($resultMissing.Count)）。" -ForegroundColor Red
exit $EXIT_FAIL
