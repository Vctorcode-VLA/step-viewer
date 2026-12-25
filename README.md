# STEP 查看器

中文 | [English](README.en.md)

免费、开源、离线的 STEP 文件（.step、.stp）查看器，有 Windows 电脑版和安卓手机版。196 MB 的装配体首次打开约 1 分钟，再次打开约 2 秒；有装配树、隐藏与孤立、剖切和测量。文件只在本机处理，不上传，不需要账号。

![查看页：左侧是装配树，右侧是三维视图](docs/images/viewer-assembly.png)

## 下载

在[最新发布页](https://github.com/Vctorcode-VLA/step-viewer/releases/latest)的附件里下载：

| 平台 | 下载哪个附件 | 要求 | 怎样用 |
| --- | --- | --- | --- |
| Windows | 名称以“（Windows）”结尾的 zip | 64 位的 Windows 10 或 11 | 解压整个文件夹，双击“启动 STEP 查看器.bat”。见[使用说明](packaging/使用说明.txt) |
| 安卓 | 名称以“（安卓）”结尾的 apk | 安卓 9 或更高版本，64 位（arm64）的手机 | 在手机上点开安装。见[安卓版使用说明](packaging/安卓版使用说明.txt) |

- 电脑版没有数字签名，安卓版没有上架应用商店，第一次运行或安装时系统会有安全提示，继续的办法写在使用说明里。
- 目标是 300 MB 以下的文件。实测过的真实文件只有 SolidWorks 导出的装配体，其他 CAD 软件导出的文件没有测过；遇到打不开或显示不对的文件，可以在 [Issues](https://github.com/Vctorcode-VLA/step-viewer/issues) 里反馈。
- 每个版本的改动和已知的局限见发布页的说明。

## 功能

- 打开应用先看到文件库：导入的文件复制到数据目录，用可嵌套的文件夹归类，显示缩略图，可以重命名、移动、删除、搜索和排序。删除文件时它的缓存一并清除。界面按统一的视觉设计实现，有浅色和深色主题，强调色在六种预设里自选。
- 打开文件时显示当前步骤和进度，可以取消；转换出各零件后按处理器核心数并行处理。196 MB 的真实装配体在电脑上首次打开约 60 秒，其中 46 到 49 秒是几何内核读文件和转换，只能单线程。
- 解析结果存入缓存，再次打开同一个文件约 2 秒。缓存按文件内容识别，文件改名或移动后仍然有效，内容变了自动重新解析。
- 查看页左侧有装配树：按层级列出零件，可以选中、隐藏、孤立和搜索，也可以直接在模型上点选；隐藏和孤立可以撤回、重做。详见[装配树](#装配树)。
- 剖切：用垂直于 X、Y 或 Z 轴的一个平面切开模型，截面按零件的颜色封口。详见[剖切](#剖切)。
- 测量：在模型上点选面、边、顶点，量直径、距离、中心距、夹角，以及距离在 X、Y、Z 方向上的分量，单位是毫米。每个结果标明是“精确几何”还是“近似值”。详见[测量](#测量)。
- 零件按 STEP 文件里的颜色显示，文件没有给颜色的用固定的调色板；视图工具条上可以切换成一律按零件区分。SolidWorks 里没有单独设过颜色的装配体，文件里只有一种默认颜色，这时按零件区分更容易看清。
- 手机版的功能与电脑版相同，界面按手机重新排过，竖屏和横屏都能用。详见[手机上的布局和操作](#手机上的布局和操作)。

| 剖切 | 测量 |
| --- | --- |
| ![剖切：用一个平面切开装配体](docs/images/viewer-section.png) | ![测量：两个圆柱面的中心距，标明“精确几何”](docs/images/viewer-measure.png) |

| 文件库 | 手机布局 |
| --- | --- |
| ![文件库：文件夹和带缩略图的文件](docs/images/library.png) | ![手机布局：文件库和查看页](docs/images/phone-layout.png) |

截图里的模型来自 NIST 公开的 [MBE PMI 测试模型](https://www.nist.gov/ctl/smart-connected-systems-division/smart-connected-manufacturing-systems-group/mbe-pmi-0)。其中的箱体装配体是用四个零件摆成的示意，不是 NIST 提供的装配体。手机布局的两张是在电脑上用手机布局拍的。

## 当前状态

完整方案见 [docs/STEP查看器开发方案.docx](docs/STEP查看器开发方案.docx)。

阶段 0（技术验证）已通过。阶段 1（最小可用版）已实现：电脑和安卓手机上各有一个应用，能打开一个 STEP 文件并旋转、平移、缩放。电脑版已于 2026 年 12 月 23 日验收。主线先做电脑版，安卓版的进度见下一段。阶段 2（大文件）的电脑版已于同日验收。阶段 3（文件管理与归类）的电脑版也已于同日验收。阶段 4（扩展功能）按装配树、剖切、测量的顺序做：装配树的电脑版已于同日验收；撤回和剖切的电脑版已于 2026 年 12 月 24 日验收；测量的电脑版也已于同日验收。当前版本是 1.1.0，电脑版和安卓版用同一个版本号。

安卓版在 `android` 分支上开发，分四项做：在手机上摸底、手机布局和触摸操作、大文件在手机上、收尾。第一项已做：2026 年 12 月 24 日把当时的安装包装到手机上试用，能启动、导入、显示和剖切，问题是界面照搬电脑版，在小屏上互相遮挡，触摸也点不中零件。第二项（手机布局和触摸操作）已于 2026 年 12 月 25 日在手机上验收，见[手机上的布局和操作](#手机上的布局和操作)。第三项（大文件在手机上）已于同日结束：在手机上量了两个大文件首次打开的用时和内存（见[测试记录](docs/测试记录.md)的“手机上的用时和内存”），据此决定不做“先粗后细”和“内存保护”。第四项（收尾）做了从别的应用打开文件、应用图标、安卓上的版本号和可以分发的签名安装包，也已于同日在手机上验收。四项都已完成，`android` 分支已于同日并回 `main`。

- 方案里阶段 2 的“先粗后细”和“内存保护”是为手机准备的，在手机上实测后决定不做：309 MB 的合成文件首次打开 4 分 13 秒，其中划网格只有 16 秒，先出粗网格省不了多少；内存峰值 3.55 GB，是那台手机内存的四分之一。
- 阶段 0 的结论：300 MB 以下的装配体直接整体读入，内存峰值约为文件大小的 5 到 8 倍，低于 16 GB 手机的 6 GB 目标；首次打开的耗时才是主要问题。数字和局限见 [docs/测试记录.md](docs/测试记录.md)。
- 阶段 0 留下的工具：`stepbench` 对比不同读法的内存、耗时和缓存大小，`make_test_assembly` 生成合成装配体。以后文件变大时可以直接用来实测。

## 技术

- 内核：C++17，用 OpenCASCADE 8.0.2 解析 STEP
- 界面：Qt 6.12.1（Qt Quick）
- 三维显示：基于 Qt 的图形接口（`QQuickRhiItem`）自行编写，不用 Qt Quick 3D。Windows 上走 Direct3D 11，安卓上走 OpenGL ES
- 文件库：导入的文件、缩略图和缓存都放在一个数据目录下，文件名是文件内容的 SHA-256，所以同样内容的文件只存一份。文件夹和归类信息存在其中的 SQLite 数据库里（用 Qt 自带的驱动）。详见[文件库](#文件库)
- 缓存：每个 STEP 文件对应一个二进制缓存文件，存装配结构、显示用的网格和测量用的几何参数（每个面、边、顶点的类型、位置和尺寸），放在数据目录的 `cache\models` 下。占用空间在界面上显示，可以手动清理；没有容量上限

## 目录

| 目录 | 内容 |
| --- | --- |
| `core/` | C++ 内核，不依赖界面。目前有读入 STEP 并划出显示用网格的接口（`model_loader.h`，带进度、取消和按零件多线程，结果里有装配层级和颜色）、读入结果的缓存文件（`model_cache.h`）、点选用的射线求交（`model_picking.h`，可以带剖切面，能选零件，也能选面、边、顶点）、测量计算（`measurement.h`）、零件指标计算、三级网格生成和网格文件写出 |
| `library/` | 文件库的存取，不依赖界面和内核：数据目录的布局、导入时的复制和核对、记录文件夹与文件的 SQLite 数据库 |
| `app/` | Qt 界面和三维显示，电脑与手机共用。只通过 `core/model_loader.h`、`core/model_cache.h`、`core/model_picking.h` 和 `core/measurement.h` 使用内核，不包含 OpenCASCADE 的头文件。界面在 `app/qml/` 下，颜色和尺寸集中在 `Theme.qml` |
| `tools/` | 阶段 0 的命令行工具：`stepbench`（内存验证）、`make_test_assembly`（生成合成装配体）、`compare_reports.py`（比对报告）、`build_occt.ps1`（构建 OpenCASCADE）、`aqt_with_compiler_dirs.py`（安装 Qt 时启动 aqtinstall） |
| `tests/` | 自动测试和小型样例文件 |
| `packaging/` | 随电脑版一起发布的使用说明、第三方许可说明和启动脚本；安卓版的使用说明、第三方许可说明、签名脚本、打包说明的脚本和应用图标的源文件（`app_icon/`） |
| `docs/` | 方案、测试记录，以及本文用的截图（`images/`） |

`_deps/` 和 `build/` 是本机生成的依赖和构建产物，不进仓库。

## 文件库

数据目录默认是 `D:\StepViewerData`，首次运行时建立；D 盘不可用时改用 `%LOCALAPPDATA%\StepViewer\data`。可以在设置里更改，重启后生效；更改只是换用另一个目录，原目录里的内容不会移动或删除。目录里有：

| 内容 | 位置 |
| --- | --- |
| 导入的文件 | `files\<哈希>.step` |
| 缩略图，第一次打开文件后生成 | `thumbnails\<哈希>.png` |
| 模型缓存 | `cache\models\<哈希>.stepcache` |
| 文件夹、文件名和归类 | `library.sqlite` |

主题、强调色、排序方式、数据目录的位置、装配树面板是否展开和颜色的显示方式记在 `%LOCALAPPDATA%\StepViewer\settings.ini` 里。阶段 2 留在 `%LOCALAPPDATA%\StepViewer\cache\models` 的缓存不再使用，也不会被自动删除。

- “全部文件”列出库里的所有文件；点文件夹只看其中的文件。一个文件只属于一个文件夹，没有归类的只出现在“全部文件”里。
- 导入的文件进入当前打开的文件夹，可以一次选多个，也可以把文件拖进窗口。导入不自动打开文件。
- 删除文件会删掉库里的副本、缩略图和缓存，导入时的原文件不受影响。删除文件夹时子文件夹一并删除，但不删文件，其中的文件变为未归类。
- 搜索在整个库里按名称查找。

| 操作 | 效果 |
| --- | --- |
| 双击，或选中后按回车 | 打开 |
| F2 | 重命名，回车确认，Esc 取消 |
| Del | 删除，先确认 |
| 右键，或文件上的“⋯” | 菜单：打开、重命名、移动到、删除 |
| Ctrl + F | 搜索 |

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

标准视图按 Y 轴朝上。左键和右键用于选择和菜单，见[装配树](#装配树)，拖动时不操作视图。

手机上的操作见[手机上的布局和操作](#手机上的布局和操作)。

## 装配树

查看页左侧的面板按 STEP 文件里的装配层级列出子装配和零件，每个零件实例一行，名称后的 `<n>` 表示它是同一个上级下的第几个相同零件。面板可以收起，开关状态会记住。

选中、隐藏的对象是零件实例；对子装配操作等于对它下面的全部零件操作。操作照 SolidWorks 的习惯：

| 操作 | 效果 |
| --- | --- |
| 单击模型上的零件，或树上的一行 | 选中，模型和树同时高亮；在模型上点选时树会展开并滚动到它 |
| Ctrl + 单击 | 加选，或取消其中一个 |
| 单击模型旁的空白处，或按 Esc | 取消选择 |
| 右键 | 菜单：隐藏或显示、孤立、缩放到所选、显示全部 |
| 光标停在零件上按 Tab | 隐藏这个零件 |
| 光标停在已隐藏零件的位置按 Shift + Tab | 显示它 |
| 行尾的眼睛 | 隐藏或显示这一行；子装配作用于全部下级 |
| Ctrl + Z，或工具栏上的“撤回” | 退回上一步对零件显示的改动 |
| Ctrl + Y，或工具栏上的“重做” | 把刚撤回的一步重新做一遍 |
| Ctrl + F | 按名称搜索零件，在搜索框里按 Esc 清空 |
| F9 | 收起或展开装配树 |

- 孤立：只显示选中的零件，其余暂时隐藏，视图顶部出现“退出孤立”。退出后回到孤立之前的隐藏状态。
- 撤回和重做只管零件的显示：隐藏、显示、孤立、退出孤立、显示全部。选择、剖切和视图的变化不算步骤，撤回也不改动它们。最多记 100 步；撤回之后又做了新的隐藏或孤立，就不能再重做。
- 隐藏、选择和撤回的记录只在这次查看期间有效，重新打开文件后全部显示。
- 不读的内容：对装配里某一个深层实例单独设的颜色（SHUO）、图层颜色、透明度，以及文件里标为不可见的零件（照常显示）。

## 剖切

视图工具条上“文件颜色”右边的按钮打开剖切，再点一次或点剖切条上的关闭按钮关掉。打开时工具条下方出现剖切条：

| 控件 | 作用 |
| --- | --- |
| X / Y / Z | 剖切面垂直于哪根轴。三个方向各自记住位置和是否反向 |
| 反向 | 换成保留另一侧。不反向时保留坐标小于剖切面的一侧 |
| 滑块 | 在模型这个方向的两端之间移动剖切面 |
| 数值框 | 剖切面在这根轴上的坐标，单位毫米。回车确认，Esc 放弃，上下方向键每次加减 1 mm |

- 同一时间只有一个剖切面。刚打开文件时它在模型中间，方向是 X。
- 截面用这个零件在装配树上的色块颜色填充；选中的零件连同截面一起高亮。
- 在截面上单击选中被切开的零件。切掉的部分点不到，右键菜单、Tab 和 Shift + Tab 也按剖切后的样子判断。
- 隐藏的零件不参与剖切。隐藏、孤立、搜索、适合窗口和标准视图照常使用。
- 网格不封闭的零件只切开，不封口，看到的是它的内壁。没有体积的曲面零件是这样，少数实体零件也是：有面没划出网格、有面单独补划过，或有小到看不见而被跳过的面。
- 剖切的边缘有 1 个像素的锯齿，零件自己的轮廓仍然平滑。
- 剖切只在这次查看期间有效，重新打开文件后关闭；缩略图不受影响。

## 测量

视图工具条上“剖切”右边的按钮打开测量，再点一次、按 Esc 或点面板上的关闭按钮退出。打开后左键单击选的是面、边、顶点，不再选零件；视图的旋转、平移、缩放和装配树照常使用。

- 光标移到模型上时，光标下的对象先变亮：离光标 8 像素以内有顶点就取顶点，否则 6 像素以内有边就取边，否则取面。
- 单击选中，最多两个。已经选了两个时再单击另一个，开始新的一次测量；单击已选中的对象取消它；单击空白处清空。
- 结果列在视图右上角的面板里，同时标在模型上：所选对象带序号，有距离时画尺寸线，X、Y、Z 三个方向的分量用红、绿、蓝三段折线表示。

只选一个对象时，给它自己的尺寸：

| 对象 | 结果 |
| --- | --- |
| 圆柱面、球面 | 直径、半径 |
| 圆锥面 | 锥角 |
| 圆环面 | 环的直径、管的直径 |
| 直线边 | 长度 |
| 圆边 | 直径、半径、圆心坐标 |
| 圆弧边 | 半径、直径、弧长、圆心坐标 |
| 曲线边 | 长度（近似值） |
| 顶点 | X、Y、Z 坐标 |
| 平面、其他曲面 | 没有，等选第二个 |

选两个对象时，先把每个对象看成一个基准：顶点、球面（球心）、圆边和圆弧边（圆心）是点；圆柱面、圆锥面、圆环面（轴线）和直线边是无限长的直线；平面是无限大的平面。然后按基准给结果：

| 两个基准 | 结果 |
| --- | --- |
| 点与点、点与直线、点与平面 | 距离 |
| 直线与直线 | 最短距离、夹角 |
| 直线与平面、平面与平面 | 平行时给距离，不平行时只给夹角 |
| 其中有其他曲面或曲线边 | 两个对象之间的最近距离（近似值） |

- 有距离时，接着列 ΔX、ΔY、ΔZ：距离两端在文件坐标系里的坐标差，取绝对值。
- 两个孔的圆柱面之间量出来的是轴线的距离，面板上叫“中心距”。圆边和圆弧边按圆心算，与 SolidWorks 默认的“中心到中心”一致：同一个孔上下两个孔口之间量出来是孔深。
- 夹角取 0 到 90 度；小于 0.005 度（显示为 0.00°）算平行。
- 长度和坐标显示三位小数，角度两位。
- 来源：结果由文件里的几何参数直接算出时标“精确几何”。其他曲面和曲线边没有解析的参数，按显示用的网格计算，标“近似值”，显示两位小数，数字前有“≈”，误差与网格的精细程度有关。
- 剖切时切掉的部分和隐藏的零件选不到，截面也不能作为测量对象。所选对象所在的零件被隐藏后，这次测量清空。
- 测量只在这次查看期间有效，不保存，也不进撤回记录。模型上的数值标签互相重叠时不会自动避让。

## 手机上的布局和操作

安卓上界面换成手机布局，功能与电脑版相同，随手机方向在竖屏和横屏两种排法之间切换。电脑版的界面和鼠标、键盘操作不受影响。

- 文件库：没有侧栏。顶栏是标题、设置和导入；子文件夹排成可以左右滑的一行，最前面的虚线框是新建文件夹；文件按网格或列表显示，网格的列数跟着屏幕宽度走，每张卡片不窄于 150（常见的手机上竖屏两列、横屏四列）。设置是单独的一页，没有数据目录的部分（文件放在应用私有的存储里）。
- 查看页：装配树、适合窗口、文件颜色、剖切、测量、视图定向六个工具，竖屏时在底部，横屏时并进顶栏；撤回和重做在顶栏。装配树、剖切、测量的面板竖屏时在工具栏上面，横屏时在左边一列，三维视图让出这块地方。装配树竖屏时占一半，可以拉满；手机上不记住它的开关，每次打开文件时是关的。
- 选中零件后左下角出现选择条：取消选择、隐藏或显示、孤立、缩放到所选，代替电脑上的右键菜单和 Tab 键。有零件被隐藏时，视图上有“已隐藏 N 个 · 显示全部”。
- 文件里有面没划出网格或有零件转换失败时，模型显示出来后在视图底部提示一次，可以关掉；电脑版是一直写在工具条上的。
- 从别的应用打开：在微信、邮件、文件管理器里对一个 STEP 文件选“用其他应用打开”，再选本应用，文件导入文件库当前所在的文件夹并直接进入查看；库里已有同样内容的文件时直接打开那一份。正在读入别的文件时，取消那一次、改读新的。安卓不认识 .step 扩展名，所以本应用也会出现在其他未知类型文件的打开方式里，选到的不是 STEP 文件时提示无法导入。只接“打开”，不接“分享”。
- 设置页最下面的“上次解析”：最近一次真正解析（没有用上缓存）的文件大小、各步用时、内存峰值、手机内存和线程数，“复制”按钮把它们复制成文字。解析途中应用被关掉时，下次打开会写明停在哪一步、关闭前占了多少内存。记录里没有文件名和零件名。内存每半秒采一次；应用在后台或熄屏时不采样，所以测量时要让应用留在前台、屏幕亮着。

| 操作 | 效果 |
| --- | --- |
| 点一下零件，或装配树上的一行 | 选中；点空白处取消选择 |
| 长按零件，或装配树上的一行 | 加选，或取消其中一个 |
| 单指拖动 | 旋转 |
| 双指拖动 | 平移 |
| 双指捏合 | 缩放 |
| 测量时点一下 | 选面、边、顶点。手指按下时对象先变亮，松开才选中；吸附的范围是电脑上的两倍 |
| 点一下文件 | 打开 |
| 文件上的“⋯”，或长按文件、文件夹 | 菜单 |
| 长按图标按钮 | 显示它的名称，松开后不触发 |
| 系统的返回键 | 依次关掉菜单或弹窗、收起装配树或设置页、清掉搜索词、回上一级文件夹；读入中等于取消；在文件库的根目录时退出应用 |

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

`step_viewer.exe` 可以带一个 STEP 文件路径作为参数：文件先导入文件库，再打开。用于自动检查的选项：

- `--data-dir 目录`：这一次运行改用指定的数据目录，设置文件也放在里面，不碰平时的文件库和设置。自动检查一律带上它。
- `--screenshot 图片.png`：带文件时，显示出模型后把窗口存成图片并退出；不带文件时截文件库页。导入或读取失败时返回非零值。
- `--no-cache`：既不读也不写模型缓存。改过内核后做检查要带上它，否则看到的是旧缓存里的结果。
- `--phone-layout 宽x高`：在电脑上用手机布局开一个这么大的窗口，鼠标左键当作手指。`--safe-margins 上,右,下,左` 与它一起用，模拟状态栏、导航条占掉的边，例如 `--phone-layout 360x800 --safe-margins 36,0,48,0`。`--then-open 文件`：命令行给出的文件显示出来约 1 秒后，像从别的应用打开那样再送进这个文件，用来检查“正在看一个文件时又来一个”；它来不及赶上 `--screenshot` 的截图，要配合外部的截图脚本用。这三个选项只用于自检，不列在 `--help` 里。

### 发布

版本号只写在根 `CMakeLists.txt` 的 `project()` 里，设置对话框底部显示的就是它。发给别人的是 `cmake --install` 生成的文件夹打成的压缩包，文件夹和压缩包都叫“STEP文件查看器v版本号”。装到一个新的文件夹里，免得带上以前留下的文件：

```powershell
cmake --install build\windows-release --prefix "build\package\release-1.1.0\STEP文件查看器v1.1.0"
```

文件夹里除了程序，还有 `packaging\` 下的使用说明、第三方许可说明和启动脚本，以及 `licenses\` 下各第三方软件许可的原文（取自本机的 OpenCASCADE 和编译器目录）。Qt 以动态库提供，OpenCASCADE 静态链接在程序里；发布时要带上这些许可文件。换了 Qt、OpenCASCADE 或编译器的版本，要同步改 `packaging\第三方许可.txt` 里的版本号；应用的版本号变了，要同步改 `packaging\使用说明.txt` 的第一行。

发布前在 PATH 只含系统目录的条件下运行一次文件夹里的程序，确认它不依赖本机装的 Qt。程序没有数字签名，别的电脑第一次运行时会出现 Windows 的安全提示，使用说明里写了怎样继续。

安卓版随同一个版本发布，发的是签过名的安装包（做法见[构建安卓版](#构建安卓版)）和一个装着说明的小压缩包。APK 是单个文件，带不了使用说明和许可原文，所以另外打包：`packaging\` 下的安卓版使用说明、安卓版第三方许可说明，加上电脑版发布文件夹里 Qt 和 OpenCASCADE 的许可原文以及 Apache 许可的原文。应用的版本号变了，`packaging\安卓版使用说明.txt` 第一行的版本号也要同步改。

```powershell
python packaging\pack_android_notes.py "build\package\release-1.1.0\STEP文件查看器v1.1.0" "build\package\release-1.1.0\STEP-viewer-android-notes-v1.1.0.zip"
```

GitHub 会去掉附件文件名里的中文，所以上传到 Release 时给每个附件另加一个中文的显示名称。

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

再打包。得到调试签名的 `build\android-arm64-release\app\android-build\step_viewer.apk`，用来确认能构建：

```powershell
cmake --preset android-arm64-release
```

```powershell
cmake --build --preset android-arm64-release --target apk
```

装到手机上和发给别人的是另一份：发布版（不可调试），用自己的密钥签名。升级安装要求签名相同，所以密钥只建一次，放在仓库之外并另外备份；密钥和密码丢了，以后的安装包就装不到旧版本上，只能卸载重装。建密钥（会询问密码）：

```powershell
& "C:\Program Files\Java\jdk-21\bin\keytool.exe" -genkeypair -v -keystore "D:\StepViewerSigning\step-viewer-release.jks" -alias stepviewer -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=STEP Viewer"
```

打包之后运行签名脚本，得到 `build\android-arm64-release\STEP文件查看器v版本号.apk`。密码由签名工具在终端里询问，不写进任何文件；密钥不在默认位置时用 `-Keystore` 和 `-Alias` 指定：

```powershell
powershell -ExecutionPolicy Bypass -File packaging\sign_android_apk.ps1
```

脚本直接调用 Gradle 出发布版，不联网，并跳过发布版默认要做的代码检查（它的依赖要另外下载，而应用没有自己的 Java 代码）。直接运行 `gradlew` 时要先设好预设里的 `GRADLE_USER_HOME` 等环境变量，否则 Gradle 会把自己重新下载到用户目录下；脚本已经这样做了。

安卓上的版本号跟着根 `CMakeLists.txt` 的 `project()` 走：`versionName` 就是版本号，`versionCode` 是主版本 × 10000 + 次版本 × 100 + 修订号。应用图标是自适应图标，两层位图和单色层在 `app\android\res\` 下，由 `packaging\app_icon\` 里的 SVG 导出成 432 × 432 的 PNG。

应用不声明联网和存储权限，并关闭了系统备份和换机迁移：文件通过系统的文件选择器导入，复制到应用私有目录下的文件库里；解析结果（网格和零件名称）也留在那里，供下次直接打开。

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

## 许可

本项目自己的代码和文档按 [MIT 许可](LICENSE)发布。

应用用到的 Qt、OpenCASCADE 等第三方软件各有自己的许可，不在 MIT 许可的范围内。发布的程序里带着它们，分发时要遵守它们的许可，说明见 [packaging/第三方许可.txt](packaging/第三方许可.txt)。`tests/samples/` 下的样例由本项目的 `make_test_assembly` 生成。
