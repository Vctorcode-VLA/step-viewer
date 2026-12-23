# STEP 查看器

在 Windows 电脑和安卓手机上离线查看 STEP 文件的独立应用：导入 STEP 文件，旋转、平移、缩放查看，并在应用内管理和归类文件。文件只在本机处理，不上传，也不需要账号。目标是能查看 300 MB 以下的文件。

完整方案见 [docs/STEP查看器开发方案.docx](docs/STEP查看器开发方案.docx)。

## 当前状态

阶段 0（技术验证）已通过。阶段 1（最小可用版）已实现：电脑和安卓手机上各有一个应用，能打开一个 STEP 文件并旋转、平移、缩放。电脑版已于 2026 年 12 月 23 日验收；安卓版能构建，尚未在手机上确认。主线先做电脑版。阶段 2（大文件）的电脑版已于同日验收。

- 打开文件时显示当前步骤和进度，可以取消；转换出各零件后按处理器核心数并行处理。196 MB 的真实装配体在电脑上首次打开约 56 秒，其中 46 到 49 秒是几何内核读文件和转换，只能单线程。
- 解析结果存入缓存，再次打开同一个文件约 2 秒。缓存按文件内容识别，文件改名或移动后仍然有效，内容变了自动重新解析。
- 方案里阶段 2 的“先粗后细”和“内存保护”是为手机准备的，等安卓版确认时再做。文件库是阶段 3 的内容。
- 不读 STEP 里的颜色，按零件用固定的调色板着色。

- 阶段 0 的结论：300 MB 以下的装配体直接整体读入，内存峰值约为文件大小的 5 到 8 倍，低于 16 GB 手机的 6 GB 目标；首次打开的耗时才是主要问题。数字和局限见 [docs/测试记录.md](docs/测试记录.md)。
- 阶段 0 留下的工具：`stepbench` 对比不同读法的内存、耗时和缓存大小，`make_test_assembly` 生成合成装配体。以后文件变大时可以直接用来实测。

## 技术

- 内核：C++17，用 OpenCASCADE 8.0.2 解析 STEP
- 界面：Qt 6.12.1（Qt Quick）
- 三维显示：基于 Qt 的图形接口（`QQuickRhiItem`）自行编写，不用 Qt Quick 3D。Windows 上走 Direct3D 11，安卓上走 OpenGL ES
- 缓存：每个 STEP 文件对应一个二进制缓存文件，存装配结构和显示用的网格，按文件内容的 SHA-256 命名，放在系统的应用缓存目录下（Windows 上是 `%LOCALAPPDATA%\StepViewer\cache\models`）。目前没有容量上限和清理界面，文件库和缓存管理是阶段 3 的内容

## 目录

| 目录 | 内容 |
| --- | --- |
| `core/` | C++ 内核，不依赖界面。目前有读入 STEP 并划出显示用网格的接口（`model_loader.h`，带进度、取消和按零件多线程）、读入结果的缓存文件（`model_cache.h`）、零件指标计算、三级网格生成和网格文件写出 |
| `app/` | Qt 界面和三维显示，电脑与手机共用。只通过 `core/model_loader.h` 和 `core/model_cache.h` 使用内核，不包含 OpenCASCADE 的头文件 |
| `tools/` | 阶段 0 的命令行工具：`stepbench`（内存验证）、`make_test_assembly`（生成合成装配体）、`compare_reports.py`（比对报告）、`build_occt.ps1`（构建 OpenCASCADE）、`aqt_with_compiler_dirs.py`（安装 Qt 时启动 aqtinstall） |
| `tests/` | 自动测试和小型样例文件 |
| `docs/` | 方案和测试记录 |

`_deps/` 和 `build/` 是本机生成的依赖和构建产物，不进仓库。

## 视图操作

电脑上与 SolidWorks 的默认设置一致，旋转和滚转都绕模型中心：

| 操作 | 效果 |
| --- | --- |
| 按住中键（滚轮）拖动 | 旋转 |
| Ctrl + 中键拖动 | 平移 |
| Shift + 中键拖动 | 缩放 |
| Alt + 中键拖动 | 绕屏幕法线滚转 |
| 滚轮 | 以光标处为中心缩放，向前滚缩小，向后滚放大 |
| 双击中键，或按 F | 适合窗口 |
| 方向键 | 旋转 15°；加 Shift 旋转 90°，加 Ctrl 平移，Alt + 左右键滚转 |
| Z，Shift + Z | 缩小，放大 |
| Ctrl + 1 到 7 | 前视、后视、左视、右视、上视、下视、等轴测 |

标准视图按 Y 轴朝上。左键和右键拖动留给以后的选择和菜单，现在不操作视图。

手机上单指拖动旋转，双指拖动平移，双指捏合缩放。

## 构建与运行

需要 CMake、Ninja、Git、Python 3，以及装在 `D:\Qt` 的 Qt 6.12.1（桌面 MinGW 套件、安卓 arm64 套件和自带的 MinGW 15.1.0）。项目全部用 Qt 自带的 MinGW 构建，不用 PATH 上的其他 gcc：Qt 官方 MinGW 版链接 msvcrt 运行库，OpenCASCADE 和本项目必须用同一套编译器才能与它链接。Qt、编译器、JDK 和 Android SDK 的路径写在 `CMakePresets.json` 和 `tools\build_occt.ps1` 里，装在别处时改这两处。

### 安装 Qt

用 aqtinstall 从 Qt 官方服务器下载，不需要 Qt 账号。aqtinstall 3.3.0 不认识 Qt 6.11 起 Windows 桌面套件的目录结构，所以通过 `tools\aqt_with_compiler_dirs.py` 启动它。先建一个放 aqtinstall 的虚拟环境：

```powershell
python -m venv D:\Qt\aqt-env
```

```powershell
D:\Qt\aqt-env\Scripts\python.exe -m pip install aqtinstall
```

再依次安装编译器、桌面套件和安卓套件。在 `D:\Qt` 下运行，把 `<仓库>` 换成本仓库的路径：

```powershell
D:\Qt\aqt-env\Scripts\aqt.exe install-tool windows desktop tools_mingw1510 qt.tools.win64_mingw1510 -O D:\Qt
```

```powershell
D:\Qt\aqt-env\Scripts\python.exe <仓库>\tools\aqt_with_compiler_dirs.py install-qt windows desktop 6.12.1 win64_mingw -m qtshadertools -O D:\Qt
```

```powershell
D:\Qt\aqt-env\Scripts\python.exe <仓库>\tools\aqt_with_compiler_dirs.py install-qt all_os android 6.12.1 android_arm64_v8a -m qtshadertools -O D:\Qt
```

经代理下载时先设置环境变量 `HTTPS_PROXY`。连接 Qt 服务器超时的话，复制 aqtinstall 自带的 `settings.ini`，调大其中的 `connection_timeout`，再用 `-c` 指定这份配置。

### 构建电脑版

首次使用先构建 OpenCASCADE。源码和结果放在 `_deps/` 下，编译约需半小时：

```powershell
powershell -File tools\build_occt.ps1
```

构建本项目并运行测试：

```powershell
cmake --preset windows-release
```

```powershell
cmake --build --preset windows-release
```

```powershell
ctest --preset windows-release
```

生成可以直接运行的文件夹 `build\package\windows`，里面带齐 Qt 和 MinGW 的运行库，程序是 `bin\step_viewer.exe`：

```powershell
cmake --install build\windows-release
```

`step_viewer.exe` 可以带一个 STEP 文件路径作为参数直接打开。再加 `--screenshot 图片.png`，会在显示出模型后把窗口存成图片并退出，读取失败时返回非零值，用来自动检查显示结果。加 `--no-cache` 时既不读也不写缓存；改过内核后做这种检查要带上它，否则看到的是旧缓存里的结果。

### 构建安卓版

只构建 arm64-v8a，最低支持安卓 9。除 Qt 的安卓套件外还需要：

- JDK 21，路径写在 `CMakePresets.json` 的 `JAVA_HOME` 里。
- Android SDK，装在 `D:\Android\Sdk`：platform-tools、platforms/android-37.0、build-tools/37.0.0 和 NDK 30.0.16248370。先从 Android 开发者网站下载命令行工具，解压到 `D:\Android\Sdk\cmdline-tools\latest`，再用它安装其余各项。它会另外下载约 0.3 GB 的自身文件，并在本机记录使用统计；把环境变量 `ANDROID_USER_HOME` 设为 `D:\Android\user-home`，这些文件就不会写到 C 盘：

```powershell
D:\Android\Sdk\cmdline-tools\latest\bin\android.exe --sdk=D:\Android\Sdk sdk install platform-tools platforms/android-37.0 build-tools/37.0.0 ndk/30.0.16248370
```

Gradle 的缓存放在 `D:\Android\gradle-home`（由预设里的 `GRADLE_USER_HOME` 指定）。首次打包要联网下载 Gradle 和安卓构建插件；经代理下载时，在这个目录的 `gradle.properties` 里写上 `systemProp.https.proxyHost`、`systemProp.https.proxyPort` 以及对应的两项 `http` 设置。

先构建安卓版的 OpenCASCADE：

```powershell
powershell -File tools\build_occt.ps1 -Target android-arm64
```

再打包。得到调试签名的 `build\android-arm64-release\app\android-build\step_viewer.apk`，可以直接拷到手机上安装：

```powershell
cmake --preset android-arm64-release
```

```powershell
cmake --build --preset android-arm64-release --target apk
```

应用不声明联网和存储权限，并关闭了系统备份：文件通过系统的文件选择器导入，读入时在应用的缓存目录里放一份临时副本，读完即删；解析结果（网格和零件名称）留在缓存目录里，供下次直接打开。

### 命令行工具

对一个 STEP 文件比较两种读法。两种模式分别运行，各写一份报告，再用脚本比对；`--cache` 指向的目录必须不存在或为空：

```powershell
build\windows-release\tools\stepbench\stepbench.exe whole 模型.step --cache build\run\cache-whole --report build\run\whole.json
```

```powershell
build\windows-release\tools\stepbench\stepbench.exe staged 模型.step --cache build\run\cache-staged --report build\run\staged.json
```

```powershell
python tools\compare_reports.py build\run\whole.json build\run\staged.json --peak-limit-gb 6
```

生成合成装配体（零件数、每个零件的实例数、每个零件的特征数、子装配数）：

```powershell
build\windows-release\tools\make_test_assembly\make_test_assembly.exe --out build\test-models\示例.step --parts 100 --instances 4 --features 20 --groups 4
```

## 约定

分支、提交、测试和文档规则统一见 [CLAUDE.md](CLAUDE.md)。
