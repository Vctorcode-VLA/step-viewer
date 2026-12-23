# 从源码构建 OpenCASCADE，只包含本项目需要的工具包。
# 源码、中间文件和安装结果都放在仓库的 _deps/ 下（已被 .gitignore 忽略）。
# 用法：powershell -File tools\build_occt.ps1 [-Target windows|android-arm64] [-Tag V8_0_2] [-Jobs 12]
#
# windows：用 Qt 自带的 MinGW。Qt 官方 MinGW 版链接 msvcrt 运行库，OpenCASCADE 必须用同一套编译器，
# 否则与 Qt 链接不到一起（MSYS2 UCRT64 的 gcc 用的是另一个运行库 UCRT）。
# android-arm64：用 Android NDK 自带的 clang 和它的 CMake 工具链文件，NDK 版本要与 Qt 安卓套件要求的一致。
param(
    [ValidateSet('windows', 'android-arm64')]
    [string]$Target = 'windows',
    [string]$Tag = 'V8_0_2',
    # 并行编译数。每个编译进程可能占用数百 MB 内存，16 GB 的电脑不宜开满全部线程。
    [int]$Jobs = 12,
    [string]$MinGWDir = 'D:\Qt\Tools\mingw1510_64',
    [string]$NdkDir = 'D:\Android\Sdk\ndk\30.0.16248370'
)
$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$src = Join-Path $root '_deps\occt-src'
$build = Join-Path $root "_deps\occt-build-$Target"
$install = Join-Path $root "_deps\occt-$Target"

if (-not (Test-Path $src)) {
    git clone --depth 1 --branch $Tag https://github.com/Open-Cascade-SAS/OCCT.git $src
    if ($LASTEXITCODE -ne 0) { throw "下载 OpenCASCADE 源码失败" }
}

# TKDESTEP：读写 STEP；TKXCAF：装配结构；TKMesh：划网格。它们依赖的其他工具包由 OpenCASCADE 的 CMake 自动补齐。
$toolkits = 'TKDESTEP;TKXCAF;TKMesh'
if ($Target -eq 'windows') {
    $gcc = Join-Path $MinGWDir 'bin\gcc.exe'
    $gxx = Join-Path $MinGWDir 'bin\g++.exe'
    if (-not (Test-Path $gxx)) { throw "找不到编译器：$gxx" }
    # 只影响本进程：让编译器自己的工具和运行库排在 PATH 上其他 MinGW 之前
    $env:PATH = (Join-Path $MinGWDir 'bin') + ';' + $env:PATH
    # TKPrim、TKBO、TKFillet：生成合成测试模型用的基本体、布尔运算和圆角，只有电脑上的命令行工具用得到
    $toolkits += ';TKPrim;TKBO;TKFillet'
    $platformArgs = @(
        "-DCMAKE_C_COMPILER=$($gcc -replace '\\','/')",
        "-DCMAKE_CXX_COMPILER=$($gxx -replace '\\','/')"
    )
} else {
    $toolchain = Join-Path $NdkDir 'build\cmake\android.toolchain.cmake'
    if (-not (Test-Path $toolchain)) { throw "找不到 NDK 工具链文件：$toolchain" }
    # android-28 是 Qt 6.12 支持的最低版本（安卓 9）；c++_shared 是 Qt 安卓版使用的 C++ 标准库
    $platformArgs = @(
        "-DCMAKE_TOOLCHAIN_FILE=$($toolchain -replace '\\','/')",
        '-DANDROID_ABI=arm64-v8a',
        '-DANDROID_PLATFORM=android-28',
        '-DANDROID_STL=c++_shared'
    )
}

# 关闭全部模块，只点名需要的工具包。
cmake -S $src -B $build -G Ninja `
    -DCMAKE_BUILD_TYPE=Release `
    @platformArgs `
    "-DINSTALL_DIR=$install" `
    -DINSTALL_DIR_LAYOUT=Unix `
    -DBUILD_LIBRARY_TYPE=Static `
    -DBUILD_MODULE_FoundationClasses=OFF `
    -DBUILD_MODULE_ModelingData=OFF `
    -DBUILD_MODULE_ModelingAlgorithms=OFF `
    -DBUILD_MODULE_Visualization=OFF `
    -DBUILD_MODULE_ApplicationFramework=OFF `
    -DBUILD_MODULE_DataExchange=OFF `
    -DBUILD_MODULE_Draw=OFF `
    "-DBUILD_ADDITIONAL_TOOLKITS=$toolkits" `
    -DUSE_FREETYPE=OFF `
    -DUSE_TK=OFF `
    -DUSE_TBB=OFF `
    -DUSE_OPENGL=OFF `
    -DBUILD_DOC_Overview=OFF `
    -DBUILD_GTEST=OFF
if ($LASTEXITCODE -ne 0) { throw "配置 OpenCASCADE 失败" }

cmake --build $build --target install --parallel $Jobs
if ($LASTEXITCODE -ne 0) { throw "编译 OpenCASCADE 失败" }

Write-Output "OpenCASCADE 已安装到 $install"
