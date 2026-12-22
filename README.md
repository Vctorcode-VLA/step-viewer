# STEP 查看器

在 Windows 电脑和安卓手机上离线查看 STEP 文件的独立应用。文件只在本机处理，不上传，也不需要账号。开发重点是 100 MB 以上的大型装配体。

完整方案见 [docs/STEP查看器开发方案.docx](docs/STEP查看器开发方案.docx)。

## 当前状态

阶段 0（技术验证）进行中，还没有界面。

- 已完成：命令行验证工具 `stepbench`，对比“整体读入”和“读一次、逐个转换”两种读法的内存、耗时和缓存大小，并检验两者结果一致。
- 已有结果：在最大 112 MB 的合成装配体上，两种读法的内存峰值都约为 0.8 GB，低于 16 GB 手机的 6 GB 目标。数字、结论和局限见 [docs/测试记录.md](docs/测试记录.md)。
- 待完成：用真实 CAD 软件导出的 STEP 文件实测；据此决定是否开发方案第 5 节的“逐个解析”（自己建索引、每次只读一个零件）。

## 技术

- 内核：C++17，用 OpenCASCADE 8.0.2 解析 STEP
- 界面（拟用）：Qt 6（Qt Quick）
- 缓存（拟用）：SQLite 加二进制网格文件

## 目录

| 目录 | 内容 |
| --- | --- |
| `core/` | C++ 内核，不依赖界面。目前有零件指标计算、三级网格生成和网格文件写出 |
| `tools/` | 阶段 0 的命令行工具：`stepbench`（内存验证）、`make_test_assembly`（生成合成装配体）、`compare_reports.py`（比对报告）、`build_occt.ps1`（构建 OpenCASCADE） |
| `tests/` | 小型样例文件 |
| `docs/` | 方案和测试记录 |

`app/`（Qt 界面和三维显示）在阶段 1 建立。`_deps/` 和 `build/` 是本机生成的依赖和构建产物，不进仓库。

## 构建与运行

需要 CMake、Ninja、Git、Python 3，以及 MSYS2 UCRT64 的 gcc 和 g++，都要在 PATH 里。

首次使用先构建 OpenCASCADE。源码和结果放在 `_deps/` 下，编译约需半小时：

```powershell
powershell -File tools\build_occt.ps1
```

构建本项目并运行测试：

```powershell
cmake --preset release
```

```powershell
cmake --build --preset release
```

```powershell
ctest --preset release
```

对一个 STEP 文件比较两种读法。两种模式分别运行，各写一份报告，再用脚本比对；`--cache` 指向的目录必须不存在或为空：

```powershell
build\release\tools\stepbench\stepbench.exe whole 模型.step --cache build\run\cache-whole --report build\run\whole.json
```

```powershell
build\release\tools\stepbench\stepbench.exe staged 模型.step --cache build\run\cache-staged --report build\run\staged.json
```

```powershell
python tools\compare_reports.py build\run\whole.json build\run\staged.json --peak-limit-gb 6
```

生成合成装配体（零件数、每个零件的实例数、每个零件的特征数、子装配数）：

```powershell
build\release\tools\make_test_assembly\make_test_assembly.exe --out build\test-models\示例.step --parts 100 --instances 4 --features 20 --groups 4
```

## 约定

分支、提交、测试和文档规则统一见 [CLAUDE.md](CLAUDE.md)。
