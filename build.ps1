# 构建脚本：需要 MinGW-w64 (gcc/g++) 与 MinHook 源码
#
# 1) 准备 MinHook（BSD-2）：
#      git clone https://github.com/TsudaKageyu/minhook third_party/minhook
#    或下载 release 解压到 third_party/minhook（需要 include/ 与 src/）
# 2) 运行：
#      pwsh -File build.ps1
#    产物：dxgi.dll
param(
    [string]$Gcc = "gcc",
    [string]$BinDir = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$mh = Join-Path $root "third_party\minhook"
if (-not (Test-Path (Join-Path $mh "src\hook.c"))) {
    throw "MinHook 未就绪：请把 https://github.com/TsudaKageyu/minhook 放到 third_party/minhook"
}
if ($BinDir) { $env:PATH = "$BinDir;$env:PATH" }

$out = Join-Path $root "dxgi.dll"
$args = @(
    "-O2", "-Wall", "-shared", "-o", $out,
    "src\th06nc_144hz.c",
    "src\thunks_dxgi.S",
    "src\proxy_dxgi.def",
    "third_party\minhook\src\hook.c",
    "third_party\minhook\src\trampoline.c",
    "third_party\minhook\src\buffer.c",
    "third_party\minhook\src\hde\hde64.c",
    "third_party\minhook\src\hde\hde32.c",
    "-Isrc", "-Ithird_party\minhook\include",
    "-static-libgcc", "-lpsapi", "-luser32"
)
Push-Location $root
try {
    & $Gcc @args
    if ($LASTEXITCODE -ne 0) { throw "build failed: $LASTEXITCODE" }
    Write-Output "built: $out"
} finally { Pop-Location }
