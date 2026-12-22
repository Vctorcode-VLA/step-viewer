# 从源码构建 OpenCASCADE，只包含读 STEP、划网格和生成测试模型需要的工具包。
# 源码、中间文件和安装结果都放在仓库的 _deps/ 下（已被 .gitignore 忽略）。
# 用法：powershell -File tools\build_occt.ps1 [-Tag V8_0_2] [-Jobs 12]
param(
    [string]$Tag = 'V8_0_2',
    # 并行编译数。每个编译进程可能占用数百 MB 内存，16 GB 的电脑不宜开满全部线程。
    [int]$Jobs = 12
)
$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$src = Join-Path $root '_deps\occt-src'
$build = Join-Path $root '_deps\occt-build'
$install = Join-Path $root '_deps\occt-install'

if (-not (Test-Path $src)) {
    git clone --depth 1 --branch $Tag https://github.com/Open-Cascade-SAS/OCCT.git $src
    if ($LASTEXITCODE -ne 0) { throw "下载 OpenCASCADE 源码失败" }
}

# 关闭全部模块，只点名需要的工具包；它们依赖的其他工具包由 OpenCASCADE 的 CMake 自动补齐。
# TKDESTEP：读写 STEP；TKXCAF：装配结构；TKMesh：划网格；
# TKPrim、TKBO、TKFillet：生成合成测试模型用的基本体、布尔运算和圆角。
cmake -S $src -B $build -G Ninja `
    -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_C_COMPILER=gcc `
    -DCMAKE_CXX_COMPILER=g++ `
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
    "-DBUILD_ADDITIONAL_TOOLKITS=TKDESTEP;TKXCAF;TKMesh;TKPrim;TKBO;TKFillet" `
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
