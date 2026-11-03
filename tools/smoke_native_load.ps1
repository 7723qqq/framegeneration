# =============================================================================
#  smoke_native_load.ps1
#  在【独立子进程】中加载 native DLL 并调用一个无副作用的 native 探针方法，
#  用来回答一个 verify_jni_bindings.ps1 回答不了的问题：
#      符号表看起来没问题，但 DLL 真的能被 JVM 装进去、并成功回调一次吗？
#
#  为什么必须是子进程，而不是 gradlew test 里的 JUnit 用例：
#    本仓库历史上出现过两簇会直接杀死 JVM 的故障——
#      (1) DLL 静态初始化期崩溃（hs_err_pid10472.log：问题帧
#          msvcp140.dll+0x12f58 <- fsr3_vulkanmod.dll+0x1974c0）
#      (2) 无 GL 上下文时调用 GL 函数导致 SIGSEGV
#    这类故障不会抛 Java 异常，而是让整个 JVM 进程消失。若放进 gradlew test，
#    一次崩溃就会连带打死构建进程本身，把"被测对象的缺陷"升级成"构建基础设施
#    的事故"。放到子进程里跑，父进程只观察退出码与 stderr，崩溃就退化成一条
#    可以分类、可以归档的数据。
#
#  退出码（与 verify_jni_bindings.ps1 保持一致）：
#    0 = 加载与探针调用均正常
#    1 = 加载失败 / 探针失败 / JVM 崩溃 / 超时
#    2 = 环境或输入问题（javac / java / DLL 缺失）
#
#  用法：
#    pwsh -File tools\smoke_native_load.ps1
#    pwsh -File tools\smoke_native_load.ps1 -DllPath src\main\cpp\dist_native\fsr_native.dll
#    pwsh -File tools\smoke_native_load.ps1 -TimeoutSeconds 120 -KeepArtifacts
# =============================================================================

[CmdletBinding()]
param(
    # 待冒烟的 DLL；默认与 verify_jni_bindings.ps1 相同（FSR3Constants.NATIVE_LIBRARY_WINDOWS）
    [string]$DllPath,

    # 子进程墙钟上限；超时即视为挂死并强杀
    [ValidateRange(5, 3600)]
    [int]$TimeoutSeconds = 60,

    # 保留临时目录（生成的 .java/.class、stdout/stderr 原始输出）便于人工排查
    [switch]$KeepArtifacts
)

$ErrorActionPreference = 'Stop'

try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch { }

# 退出码常量
$EXIT_OK = 0
$EXIT_FAIL = 1
$EXIT_ENV = 2

# 子进程（生成的 Java 程序）自定义退出码，刻意避开 0/1 以便与
# "JVM 因未捕获异常退出(1)" 和 "原生崩溃(负数/大数)" 区分开
$CHILD_LOAD_FAILED = 10
$CHILD_PROBE_UNLINKED = 11
$CHILD_PROBE_FAILED = 12

# 脚本位于 <repo>\tools\ 之下，故父目录才是仓库根
$ScriptDir = $PSScriptRoot
$RepoRoot = Split-Path -Parent $ScriptDir

# 崩溃产物归档目录（构建输出目录，不污染仓库根）
$ArtifactDir = Join-Path $RepoRoot 'build\smoke'

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "  Native 冒烟加载 (smoke_native_load)" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ""

# -----------------------------------------------------------------------------
# 工具函数
# -----------------------------------------------------------------------------

function Write-EnvError {
    param([string]$Message)
    Write-Host "[ENV ] $Message" -ForegroundColor Red
}

function Get-JdkToolPath {
    param([string]$ToolName)
    $cmd = Get-Command $ToolName -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    if ($env:JAVA_HOME) {
        $candidate = Join-Path $env:JAVA_HOME "bin\$ToolName.exe"
        if (Test-Path $candidate) { return $candidate }
    }
    return $null
}

function Get-RepoRelativePath {
    param([string]$FullPath)
    if ($FullPath.StartsWith($RepoRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
        return $FullPath.Substring($RepoRoot.Length).TrimStart('\', '/')
    }
    return $FullPath
}

# Start-Process 在 Windows PowerShell 5.1 下不会自动为含空格的参数加引号，
# 必须自己拼一条已正确转义的命令行，否则带空格的路径会被拆成多个参数。
function ConvertTo-CommandLine {
    param([string[]]$Arguments)
    $quoted = foreach ($a in $Arguments) {
        if ($a -match '[\s"]') { '"' + ($a -replace '"', '\"') + '"' } else { $a }
    }
    return ($quoted -join ' ')
}

# Windows 原生崩溃的退出码是 NTSTATUS，PowerShell 读回来是有符号 Int32
# （例如 0xC0000005 -> -1073741819），必须转回无符号才能查表。
function ConvertTo-NtStatusHex {
    param([int]$ExitCode)
    $unsigned = [uint32]([int64]$ExitCode -band 0xFFFFFFFFL)
    return ('0x{0:X8}' -f $unsigned)
}

# 子进程的重定向输出是原始字节：Java 层被强制成 UTF-8，但 JVM 启动器自身的
# 本地化消息仍走系统 ANSI 代码页。先按严格 UTF-8 解，失败再回落到 ANSI，
# 否则中文 Windows 上的启动器报错会显示成乱码，直接掩盖真正的失败原因。
function Read-RedirectedStream {
    param([string]$Path)
    if (-not (Test-Path $Path)) { return '' }
    $bytes = [System.IO.File]::ReadAllBytes($Path)
    if ($bytes.Length -eq 0) { return '' }
    try {
        $strict = New-Object System.Text.UTF8Encoding($false, $true)
        return $strict.GetString($bytes)
    }
    catch {
        try {
            $ansi = [System.Text.Encoding]::GetEncoding([System.Globalization.CultureInfo]::CurrentCulture.TextInfo.ANSICodePage)
            return $ansi.GetString($bytes)
        }
        catch {
            return [System.Text.Encoding]::UTF8.GetString($bytes)
        }
    }
}

function Get-NtStatusDescription {
    param([string]$Hex)
    $map = @{
        '0xC0000005' = 'ACCESS_VIOLATION - 读写非法地址（空指针 / 野指针 / 已释放内存）'
        '0xC0000374' = 'HEAP_CORRUPTION - 堆损坏（越界写 / 重复释放）'
        '0xC000001D' = 'ILLEGAL_INSTRUCTION - 非法指令（多为跳到了非代码地址）'
        '0xC0000409' = 'STACK_BUFFER_OVERRUN - 栈缓冲区溢出 / __fastfail'
        '0xC00000FD' = 'STACK_OVERFLOW - 栈溢出（无限递归）'
        '0xC0000135' = 'DLL_NOT_FOUND - 依赖 DLL 缺失'
        '0xC0000142' = 'DLL_INIT_FAILED - DLL 静态初始化失败（DllMain / 全局构造函数）'
        '0xC000007B' = 'INVALID_IMAGE_FORMAT - 映像格式不匹配（32/64 位混用）'
        '0x80000003' = 'BREAKPOINT - 触发调试断点'
    }
    if ($map.ContainsKey($Hex)) { return $map[$Hex] }
    return '未知 NTSTATUS'
}

# -----------------------------------------------------------------------------
# 1. 解析参数与环境
# -----------------------------------------------------------------------------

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

if (-not (Test-Path $DllPath)) {
    Write-EnvError "DLL 不存在: $DllPath"
    Write-EnvError "请先执行 .\build_native.ps1 生成 native 库，或用 -DllPath 指定。"
    exit $EXIT_ENV
}
$DllPath = (Resolve-Path $DllPath).Path

$javac = Get-JdkToolPath -ToolName 'javac'
if (-not $javac) {
    Write-EnvError "javac 未找到。请设置 JAVA_HOME（需 JDK 17），或把 javac 放到 PATH。"
    exit $EXIT_ENV
}

$java = Get-JdkToolPath -ToolName 'java'
if (-not $java) {
    Write-EnvError "java 未找到。请设置 JAVA_HOME（需 JDK 17），或把 java 放到 PATH。"
    exit $EXIT_ENV
}

Write-Host "仓库根   : $RepoRoot" -ForegroundColor Gray
Write-Host "目标 DLL : $(Get-RepoRelativePath $DllPath)  ($([math]::Round((Get-Item $DllPath).Length / 1MB, 2)) MB)" -ForegroundColor Gray
Write-Host "javac    : $javac" -ForegroundColor Gray
Write-Host "java     : $java" -ForegroundColor Gray
Write-Host "超时     : $TimeoutSeconds 秒" -ForegroundColor Gray
Write-Host ""

# -----------------------------------------------------------------------------
# 2. 生成临时探针程序
# -----------------------------------------------------------------------------
#
#  探针方法选择：com.framegeneration.fsr3.FSR3Native.getVersion()
#
#  为什么是它，而不是任务候选里的 initialize / shutdown / cleanup：
#    * initialize  有副作用：SetDebugMode() 改全局调试开关、写 g_debugModeEnabled，
#                  并访问 FSR3ContextManager 的 Vulkan 单例（fsr_jni_core.cpp:219+）；
#                  而且它带 6 个参数，不是无参查询。
#    * shutdown / cleanup 是销毁型接口，语义上要求"先初始化过"，
#                  在未初始化状态下调用等于让被测代码走一条非预期路径。
#    * getVersion  是纯查询：整个实现只有 env->NewStringUTF("3.0.4")
#                  （fsr_jni_core.cpp:105-116），不碰 Vulkan、不碰 OpenGL、
#                  不改任何全局状态，且四份候选 DLL 都导出了它的裸名。
#                  它成功返回即证明：DLL 已映射 + JNI_OnLoad 已放行
#                  （JNI_OnLoad 返回值不被 JVM 接受时 System.load 会直接抛错）
#                  + JNI 符号解析与回调链路通畅。
#
#  为什么自己生成一个同名 FSR3Native 类，而不是复用仓库里已编译的那个：
#    JNI 短名由类的全限定名推导，必须是
#      Java_com_framegeneration_fsr3_FSR3Native_getVersion，
#    所以探针类的 FQCN 只能是 com.framegeneration.fsr3.FSR3Native。
#    但仓库里那个真类的静态块会走 SelfContainedNativeLoader，并依赖 log4j /
#    jetbrains annotations / FSR3Manager 等一大票运行期类；把它拉进来会让冒烟
#    测试的失败原因混入"classpath 没配好"这种噪声。这里生成的是一个只声明单个
#    探针方法的最小替身，只存在于临时目录，绝不进入仓库 classpath。

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$tempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("fsr3-smoke-" + [guid]::NewGuid().ToString('N').Substring(0, 12))
$srcDir = Join-Path $tempRoot 'src\com\framegeneration\fsr3'
$classDir = Join-Path $tempRoot 'classes'
New-Item -ItemType Directory -Path $srcDir -Force | Out-Null
New-Item -ItemType Directory -Path $classDir -Force | Out-Null

$javaSource = @'
package com.framegeneration.fsr3;

/**
 * Minimal stand-in generated by tools/smoke_native_load.ps1.
 *
 * Lives only in a temporary directory; never added to the repository classpath.
 * The fully qualified name must stay com.framegeneration.fsr3.FSR3Native because
 * the JNI short symbol name is derived from it:
 *     Java_com_framegeneration_fsr3_FSR3Native_getVersion
 *
 * Every stage marker is printed and flushed BEFORE the risky call it guards, so
 * that a hard JVM crash still leaves the last reached stage on stdout.
 */
public final class FSR3Native {

    private static final int EXIT_OK = 0;
    private static final int EXIT_LOAD_FAILED = 10;
    private static final int EXIT_PROBE_UNLINKED = 11;
    private static final int EXIT_PROBE_FAILED = 12;

    private FSR3Native() {
    }

    /**
     * Probe: pure query. The C++ side only performs env->NewStringUTF("3.0.4")
     * (src/main/cpp/fsr_jni_core.cpp:105-116) - no Vulkan, no OpenGL, no global
     * mutation, therefore safe to call on a bare JVM with no render context.
     */
    private static native String getVersion();

    private static void mark(String text) {
        System.out.println("[SMOKE] " + text);
        System.out.flush();
    }

    private static void fail(String kind, Throwable error, int code) {
        System.out.flush();
        System.err.println("[SMOKE] " + kind + " " + error.getClass().getName() + ": " + error.getMessage());
        error.printStackTrace();
        System.err.flush();
        System.exit(code);
    }

    public static void main(String[] argv) {
        if (argv.length != 1) {
            System.err.println("[SMOKE] usage: FSR3Native <absolute-dll-path>");
            System.err.flush();
            System.exit(EXIT_PROBE_FAILED);
            return;
        }
        final String dll = argv[0];

        mark("stage=load-begin dll=" + dll);
        try {
            System.load(dll);
        } catch (Throwable t) {
            fail("load-failed", t, EXIT_LOAD_FAILED);
            return;
        }
        mark("stage=load-ok");

        mark("stage=probe-begin method=getVersion");
        final String version;
        try {
            version = getVersion();
        } catch (UnsatisfiedLinkError e) {
            fail("probe-unlinked method=getVersion", e, EXIT_PROBE_UNLINKED);
            return;
        } catch (Throwable t) {
            fail("probe-failed method=getVersion", t, EXIT_PROBE_FAILED);
            return;
        }
        mark("stage=probe-ok value=" + version);

        mark("result=success");
        System.exit(EXIT_OK);
    }
}
'@

$srcFile = Join-Path $srcDir 'FSR3Native.java'
[System.IO.File]::WriteAllText($srcFile, $javaSource, (New-Object System.Text.UTF8Encoding($false)))

Write-Host "[1/3] 编译临时探针程序..." -ForegroundColor Yellow
$javacOut = & $javac '-encoding' 'UTF-8' '-d' $classDir $srcFile 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-EnvError "javac 编译临时探针失败 (exit=$LASTEXITCODE):"
    $javacOut | ForEach-Object { Write-Host "      $_" -ForegroundColor Red }
    if (-not $KeepArtifacts) { Remove-Item -Path $tempRoot -Recurse -Force -ErrorAction SilentlyContinue }
    exit $EXIT_ENV
}
Write-Host "      已编译: com.framegeneration.fsr3.FSR3Native（仅含 getVersion 探针）" -ForegroundColor Gray

# -----------------------------------------------------------------------------
# 3. 在独立子进程中运行
# -----------------------------------------------------------------------------

$stdoutFile = Join-Path $tempRoot 'stdout.txt'
$stderrFile = Join-Path $tempRoot 'stderr.txt'

# -XX:ErrorFile 把 hs_err 直接写进临时目录：仓库根已经躺了 12 个 hs_err_pid*.log，
#               默认行为（写当前工作目录）只会让它继续增殖。
# -XX:-CreateCoredumpOnCrash 避免顺带生成几百 MB 的 minidump。
# -XX:-ShowMessageBoxOnError 避免崩溃时弹模态框把子进程挂到超时。
# -Xcheck:jni 会显著改变 JNI 行为并放大误报，这里刻意不启用。
#
# 注意数组字面量里的括号：PowerShell 中 ',' 的优先级高于 '+'，写成
#   '-XX:ErrorFile=' + (Join-Path ...), '-XX:-CreateCoredumpOnCrash', ...
# 会被解析成 '-XX:ErrorFile=' + (整个后续数组)，最终塌缩成一个字符串元素，
# 于是 java 收到一个巨型参数并直接打印 usage。必须显式加外层括号。
$jvmArgs = @(
    ('-XX:ErrorFile=' + (Join-Path $tempRoot 'hs_err_pid%p.log')),
    '-XX:-CreateCoredumpOnCrash',
    '-XX:-ShowMessageBoxOnError',
    # 固定 JVM 层输出为英文 + UTF-8，避免本地化消息以 ANSI 代码页写出后变成乱码，
    # 也让下面的分类正则不随系统语言漂移
    '-Duser.language=en',
    '-Duser.country=US',
    '-Dstdout.encoding=UTF-8',
    '-Dstderr.encoding=UTF-8',
    '-cp', $classDir,
    'com.framegeneration.fsr3.FSR3Native',
    $DllPath
)

Write-Host "[2/3] 子进程中加载 DLL 并调用 getVersion()..." -ForegroundColor Yellow
$startTime = Get-Date

$proc = Start-Process -FilePath $java `
    -ArgumentList (ConvertTo-CommandLine $jvmArgs) `
    -WorkingDirectory $tempRoot `
    -RedirectStandardOutput $stdoutFile `
    -RedirectStandardError $stderrFile `
    -NoNewWindow -PassThru

$exitedInTime = $proc.WaitForExit($TimeoutSeconds * 1000)
$timedOut = -not $exitedInTime
if ($timedOut) {
    try { $proc.Kill() } catch { }
    try { [void]$proc.WaitForExit(5000) } catch { }
}
$elapsed = [math]::Round(((Get-Date) - $startTime).TotalSeconds, 2)

$childExit = -1
try { $childExit = $proc.ExitCode } catch { $childExit = -1 }

$stdoutText = Read-RedirectedStream -Path $stdoutFile
$stderrText = Read-RedirectedStream -Path $stderrFile

Write-Host "      子进程结束: exit=$childExit, 耗时 $elapsed 秒" -ForegroundColor Gray

# -----------------------------------------------------------------------------
# 4. 收集崩溃产物（临时目录 + 仓库根的漏网之鱼）
# -----------------------------------------------------------------------------

function Save-CrashArtifact {
    param([datetime]$Since)

    $collected = New-Object System.Collections.Generic.List[string]

    # 临时目录里的一律是本次产物；仓库根只取本次运行之后新生成的，
    # 绝不动此前已存在的历史 hs_err（那属于其它排查线索）。
    $candidates = New-Object System.Collections.Generic.List[System.IO.FileInfo]
    foreach ($f in @(Get-ChildItem -Path $tempRoot -Recurse -File -Include 'hs_err_pid*.log', 'replay_pid*.log' -ErrorAction SilentlyContinue)) {
        $candidates.Add($f)
    }
    foreach ($f in @(Get-ChildItem -Path $RepoRoot -File -Filter 'hs_err_pid*.log' -ErrorAction SilentlyContinue)) {
        if ($f.LastWriteTime -ge $Since) { $candidates.Add($f) }
    }
    if ($candidates.Count -eq 0) { return , $collected }

    if (-not (Test-Path $ArtifactDir)) {
        New-Item -ItemType Directory -Path $ArtifactDir -Force | Out-Null
    }
    foreach ($f in $candidates) {
        $dest = Join-Path $ArtifactDir ("$stamp-" + $f.Name)
        Move-Item -Path $f.FullName -Destination $dest -Force
        $collected.Add($dest)
    }
    return , $collected
}

function Get-ProblematicFrame {
    param([string]$HsErrPath)
    $lines = @(Get-Content -Path $HsErrPath -TotalCount 200 -ErrorAction SilentlyContinue)
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match '^#\s*Problematic frame:') {
            if ($i + 1 -lt $lines.Count) { return ($lines[$i + 1] -replace '^#\s*', '').Trim() }
            return ''
        }
    }
    return ''
}

$crashLogs = Save-CrashArtifact -Since $startTime
$hsErrLogs = @($crashLogs | Where-Object { (Split-Path -Leaf $_) -like '*hs_err_pid*' })

# -----------------------------------------------------------------------------
# 5. 分类判定
# -----------------------------------------------------------------------------

Write-Host "[3/3] 分类判定..." -ForegroundColor Yellow
Write-Host ""

$sawBegin = $stdoutText -match '(?m)^\[SMOKE\] stage=load-begin'
$sawSuccess = $stdoutText -match '(?m)^\[SMOKE\] result=success\s*$'
$sawLoadOk = $stdoutText -match '(?m)^\[SMOKE\] stage=load-ok\s*$'
$hasJavaError = ($stderrText -match '(?m)^\[SMOKE\] (load-failed|probe-unlinked|probe-failed)') -or
                ($stderrText -match 'Exception in thread')

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "  结论" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan

$verdict = $EXIT_FAIL

if ($timedOut) {
    Write-Host "  [超时] 子进程 $TimeoutSeconds 秒内未结束，已强制终止。" -ForegroundColor Red
    $stage = if ($sawLoadOk) { '已完成 System.load，卡在 getVersion() 调用' } else { '卡在 System.load 阶段（DLL 静态初始化或 JNI_OnLoad 挂死）' }
    Write-Host "  最后到达: $stage" -ForegroundColor Red
    Write-Host "  建议: 用 -TimeoutSeconds 放宽后重跑；若仍挂死，attach 调试器看主线程栈。" -ForegroundColor Yellow
}
elseif (-not $sawBegin) {
    # 连第一个 marker 都没打出来 = 探针程序压根没跑起来（JVM 启动器拒绝了命令行、
    # 主类找不到等）。这跟"DLL 有问题"是两码事，必须归到环境问题，不能误报成崩溃。
    Write-Host "  [环境] 探针程序未能启动，子进程 exit=$childExit，DLL 尚未被加载。" -ForegroundColor Red
    Write-Host "  含义: JVM 启动阶段就失败了（命令行被拒 / 主类缺失），与被测 DLL 无关。" -ForegroundColor Yellow
    $verdict = $EXIT_ENV
}
elseif ($childExit -eq 0 -and $sawSuccess) {
    $version = ''
    if ($stdoutText -match '(?m)^\[SMOKE\] stage=probe-ok value=(.+?)\s*$') { $version = $Matches[1] }
    Write-Host "  [正常] DLL 加载成功，探针 getVersion() 返回: $version" -ForegroundColor Green
    Write-Host "  含义: DLL 已映射、JNI_OnLoad 放行、JNI 符号解析与回调链路均通畅。" -ForegroundColor Green
    $verdict = $EXIT_OK
}
elseif ($childExit -eq $CHILD_LOAD_FAILED) {
    Write-Host "  [加载失败] System.load 抛出异常，DLL 未能装入 JVM。" -ForegroundColor Red
    Write-Host "  常见原因: 依赖 DLL 缺失（vulkan-1 / MSVC 运行库）、位数不匹配、JNI_OnLoad 返回了不被接受的版本。" -ForegroundColor Yellow
}
elseif ($childExit -eq $CHILD_PROBE_UNLINKED) {
    Write-Host "  [符号未绑定] DLL 装入成功，但 getVersion() 抛 UnsatisfiedLinkError。" -ForegroundColor Red
    Write-Host "  含义: 该 DLL 未以裸名导出 Java_com_framegeneration_fsr3_FSR3Native_getVersion。" -ForegroundColor Yellow
    Write-Host "  下一步: pwsh -File tools\verify_jni_bindings.ps1 -DllPath $(Get-RepoRelativePath $DllPath)" -ForegroundColor Yellow
}
elseif ($childExit -eq $CHILD_PROBE_FAILED) {
    Write-Host "  [探针失败] getVersion() 调用抛出了非 UnsatisfiedLinkError 的异常。" -ForegroundColor Red
    Write-Host "  下一步: 查看下方 stderr 摘要中的 Java 栈。" -ForegroundColor Yellow
}
elseif ($hasJavaError) {
    Write-Host "  [Java 层失败] 子进程以 exit=$childExit 结束，并留下了 Java 异常。" -ForegroundColor Red
}
else {
    # 无 Java 异常 + 非预期退出码 = JVM 进程被原生代码打死
    $hex = ConvertTo-NtStatusHex -ExitCode $childExit
    Write-Host "  [JVM 崩溃] 子进程异常终止，无 Java 异常。" -ForegroundColor Red
    Write-Host "  退出码 : $childExit  ($hex)" -ForegroundColor Red
    Write-Host "  含义   : $(Get-NtStatusDescription -Hex $hex)" -ForegroundColor Red
    $stage = if ($sawLoadOk) { 'System.load 已成功，崩在 getVersion() 调用或 JVM 退出阶段' } else { 'System.load 期间崩溃（DLL 静态初始化 / JNI_OnLoad）' }
    Write-Host "  阶段   : $stage" -ForegroundColor Red
    if ($sawSuccess) {
        Write-Host "  注意   : 探针本身已成功返回，崩溃发生在 JVM 退出阶段（JNI_OnUnload / 全局析构）。" -ForegroundColor Magenta
    }
}

foreach ($log in $hsErrLogs) {
    $frame = Get-ProblematicFrame -HsErrPath $log
    Write-Host ""
    Write-Host "  hs_err : $(Get-RepoRelativePath $log)" -ForegroundColor Magenta
    if ($frame) {
        Write-Host "  问题帧 : $frame" -ForegroundColor Magenta
    }
    else {
        Write-Host "  问题帧 : （该 hs_err 中未找到 Problematic frame 行）" -ForegroundColor DarkYellow
    }
}

# -----------------------------------------------------------------------------
# 6. 原始输出摘要
# -----------------------------------------------------------------------------

function Write-StreamExcerpt {
    param([string]$Title, [string]$Text, [string]$Color, [int]$MaxLines = 20)
    if (-not $Text.Trim()) { return }
    $lines = @($Text -split "`r?`n" | Where-Object { $_.Trim() })
    Write-Host ""
    Write-Host "--- $Title（$($lines.Count) 行）---" -ForegroundColor $Color
    $shown = [Math]::Min($lines.Count, $MaxLines)
    for ($i = 0; $i -lt $shown; $i++) { Write-Host "  $($lines[$i])" }
    if ($lines.Count -gt $shown) {
        Write-Host "  ... 另有 $($lines.Count - $shown) 行未显示（用 -KeepArtifacts 保留完整输出）" -ForegroundColor DarkGray
    }
}

Write-StreamExcerpt -Title '子进程 stdout' -Text $stdoutText -Color 'Gray'
Write-StreamExcerpt -Title '子进程 stderr' -Text $stderrText -Color 'DarkYellow'

# -----------------------------------------------------------------------------
# 7. 收尾：失败时把原始输出留档，然后清理临时目录
# -----------------------------------------------------------------------------

if ($verdict -ne $EXIT_OK) {
    if (-not (Test-Path $ArtifactDir)) {
        New-Item -ItemType Directory -Path $ArtifactDir -Force | Out-Null
    }
    foreach ($f in @($stdoutFile, $stderrFile)) {
        if (Test-Path $f) {
            Copy-Item -Path $f -Destination (Join-Path $ArtifactDir "$stamp-$(Split-Path -Leaf $f)") -Force
        }
    }
    Write-Host ""
    Write-Host "失败产物已归档: $(Get-RepoRelativePath $ArtifactDir)" -ForegroundColor Cyan
}

if ($KeepArtifacts) {
    Write-Host ""
    Write-Host "临时目录已保留: $tempRoot" -ForegroundColor Cyan
}
else {
    Remove-Item -Path $tempRoot -Recurse -Force -ErrorAction SilentlyContinue
}

Write-Host ""
if ($verdict -eq $EXIT_OK) {
    Write-Host "冒烟通过: DLL 可被 JVM 加载，且 native 回调正常。" -ForegroundColor Green
    exit $EXIT_OK
}
if ($verdict -eq $EXIT_ENV) {
    Write-Host "冒烟未执行: 环境问题，被测 DLL 未获得真正的加载机会。" -ForegroundColor Red
    exit $EXIT_ENV
}

Write-Host "冒烟失败: 详见上方结论。" -ForegroundColor Red
exit $EXIT_FAIL
