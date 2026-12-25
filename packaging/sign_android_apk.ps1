# 出一个可以发给别人安装的安卓 APK：发布版（不可调试），用自己的密钥签名。
# 用法（在仓库根目录的 PowerShell 里）：
#   cmake --build --preset android-arm64-release --target apk
#   .\packaging\sign_android_apk.ps1
# 密钥的密码由 apksigner 在终端里询问，不写进任何文件，也不出现在命令行里。
# 升级安装要求签名相同：密钥文件和密码丢了，以后的 APK 就装不到旧版本上。
param(
    [string]$Keystore = "D:\StepViewerSigning\step-viewer-release.jks",
    [string]$Alias = "stepviewer"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$androidBuild = Join-Path $root "build\android-arm64-release\app\android-build"

if (-not (Test-Path $Keystore)) {
    throw "找不到密钥文件：$Keystore（用 -Keystore 指定实际的位置）"
}
if (-not (Test-Path (Join-Path $androidBuild "gradlew.bat"))) {
    throw "还没有构建过安卓版，先运行：cmake --build --preset android-arm64-release --target apk"
}

# JDK、Android SDK、Gradle 缓存的位置和构建时用同一份，只在 CMakePresets.json 里维护
$presets = Get-Content -Raw -Encoding UTF8 (Join-Path $root "CMakePresets.json") | ConvertFrom-Json
$preset = $presets.configurePresets | Where-Object { $_.name -eq "android-arm64-release" }
foreach ($variable in $preset.environment.PSObject.Properties) {
    Set-Item -Path "env:$($variable.Name)" -Value $variable.Value
}

$cmakeLists = Get-Content -Raw -Encoding UTF8 (Join-Path $root "CMakeLists.txt")
if ($cmakeLists -notmatch 'project\(step_viewer VERSION ([0-9.]+)') {
    throw "在根 CMakeLists.txt 里没有找到版本号"
}
$version = $Matches[1]

# cmake 的 apk 目标出的是调试版。这里在它准备好的目录上再出一份发布版：
# --offline 不联网；发布版默认要跑的代码检查需要另外下载依赖，而应用没有自己的 Java 代码，所以跳过
Push-Location $androidBuild
try {
    & .\gradlew.bat assembleRelease --offline -x lintVitalAnalyzeRelease -x lintVitalReportRelease -x lintVitalRelease
    if ($LASTEXITCODE -ne 0) {
        throw "发布版构建失败"
    }
} finally {
    Pop-Location
}
$unsigned = Join-Path $androidBuild "build\outputs\apk\release\android-build-release-unsigned.apk"

$buildTools = Get-ChildItem (Join-Path $env:ANDROID_SDK_ROOT "build-tools") -Directory | Sort-Object Name | Select-Object -Last 1
$apksigner = Join-Path $buildTools.FullName "apksigner.bat"

# 先签到一个英文名的文件，再改成中文名：批处理对中文路径的处理靠不住
$outputDir = Join-Path $root "build\android-arm64-release"
$signed = Join-Path $outputDir "step_viewer-release.apk"
& $apksigner sign --ks $Keystore --ks-key-alias $Alias --v4-signing-enabled false --out $signed $unsigned
if ($LASTEXITCODE -ne 0) {
    throw "签名失败（密码不对，或者别名不是 $Alias）"
}
& $apksigner verify $signed
if ($LASTEXITCODE -ne 0) {
    throw "签名校验没有通过"
}
$final = Join-Path $outputDir "STEP文件查看器v$version.apk"
Move-Item -Force $signed $final
Write-Host "已签名：$final"
