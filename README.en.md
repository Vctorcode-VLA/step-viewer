# STEP Viewer

[中文](README.md) | English

A free, open-source, offline viewer for STEP files (.step, .stp) on Windows and Android. A 196 MB assembly opens in about one minute the first time and in about two seconds after that. It has an assembly tree, hide and isolate, a section view, and measurement. On Windows it can also collect the parts you want made into a list and export them as STEP files with a bill of materials. Files are processed on your device only: nothing is uploaded and no account is needed.

![Viewer: assembly tree on the left, 3D view on the right](docs/images/viewer-assembly.png)

> The interface is in Chinese only for now. The screenshots show what it looks like.

## Download

Get the files from the latest release page. The latest version is 1.3.0 for both Windows and Android.

| Platform | Which asset | Requires | How to run |
| --- | --- | --- | --- |
| Windows | In the [latest release](https://github.com/Vctorcode-VLA/step-viewer/releases/latest), the zip whose name ends with “（Windows）” | 64-bit Windows 10 or 11 | Unzip the whole folder, then double-click `启动 STEP 查看器.bat` |
| Android | In the [latest release](https://github.com/Vctorcode-VLA/step-viewer/releases/latest), the apk | Android 9 or later, 64-bit (arm64) phone | Open the apk on the phone to install it |

- The Windows build is not code-signed. On first run Windows may show “Windows protected your PC”: click “More info”, then “Run anyway”.
- The Android app is not on any app store. Android will ask you to allow installing unknown apps and may warn that the app has not been scanned.
- The target is files up to 300 MB. The only real-world files tested so far are assemblies exported from SolidWorks. If a file fails to open or looks wrong, please report it in [Issues](https://github.com/Vctorcode-VLA/step-viewer/issues).

### New in 1.3.0

Released on 31 December 2026. The Android package was added to the release page later the same day, going straight from 1.1.0 to 1.3.0:

| Addition | What it does |
| --- | --- |
| Transparent parts | Make the parts in front semi-transparent to see what is inside or behind them. A click passes through transparent parts and selects the part behind. On Windows, toggle it from the right-click menu (“透明” and “取消透明”). On a phone, tap “透明” on the selection bar, and tap the same spot again to select the transparent part itself. It can be undone |
| Circles and arcs in measurement (now on Android) | Distances to circles, arcs and between two parallel cylinders can be switched between center, minimum and maximum. On Windows since 1.2.0 |

![The lid and the box made transparent, showing the parts inside](docs/images/viewer-transparent.png)

![On a phone: picking the part under a transparent lid; minimum distance from an arc to a vertex](docs/images/phone-transparent-and-distance.png)

Existing features and imported files are not affected. On Windows, replace the old folder with the new one; on Android, install over the old version. For what was new in 1.2.0, see [its release page](https://github.com/Vctorcode-VLA/step-viewer/releases/tag/v1.2.0).

## Features

- **File library.** Imported files are copied into a data folder and organized in nested folders, with thumbnails, rename, move, delete, search and sort. Light and dark themes.
- **Large files.** Opening shows the current step and progress and can be cancelled. Parts are meshed in parallel on all CPU cores.
- **Cache.** Parsed results are cached, so reopening the same file takes about two seconds. The cache follows the file's content, so renaming or moving the file keeps it valid.
- **Assembly tree.** Lists sub-assemblies and parts by level. Select, hide, isolate and search parts, or click them in the 3D view. Parts can also be made transparent. Hide, transparency and isolate can be undone and redone.
- **Section view.** Cuts the model with one plane perpendicular to the X, Y or Z axis. Cut faces are capped in each part's color.
- **Measurement.** Pick faces, edges and vertices to get diameter, distance, center distance, angle, and the X, Y and Z components of a distance, in millimeters. Distances to circles and arcs can be switched between center, minimum and maximum. Each result is marked as exact geometry or as an approximation.
- **Machining lists (Windows).** Group the parts to be made by process and material, fill in quantities and notes, and export each list as a folder of STEP files with a bill of materials. See [Machining lists](#machining-lists).
- **Colors.** Parts use the colors stored in the STEP file, or a fixed palette when the file has none. One click switches to a distinct color per part.
- **Android.** The library, assembly tree, section view and measurement in a phone layout, portrait and landscape. Transparent parts and the distance modes are also in the phone layout (since Android 1.3.0). Machining lists and the other additions since 1.2.0 are Windows-only. STEP files can be opened from other apps. The app requests no permissions and does not use the network.

| Section view | Measurement |
| --- | --- |
| ![Section view: one plane cutting an assembly](docs/images/viewer-section.png) | ![Measurement: center distance between two cylinders, marked as exact geometry](docs/images/viewer-measure.png) |

| File library | Phone layout |
| --- | --- |
| ![File library: folders and files with thumbnails](docs/images/library.png) | ![Phone layout: file library and viewer](docs/images/phone-layout.png) |

| Machining list | Tree follows the 3D view |
| --- | --- |
| ![Machining list: dragging a part from the assembly tree into the list on the right](docs/images/machining-add-part-drag.png) | ![Clicking a part in the 3D view: the tree scrolls to it, its hidden portion shows through, and its coordinate axes are drawn](docs/images/viewer-tree-follow.png) |

The models in the screenshots come from the public [NIST MBE PMI test models](https://www.nist.gov/ctl/smart-connected-systems-division/smart-connected-manufacturing-systems-group/mbe-pmi-0). The box assembly is an arrangement of four of those parts made for illustration, not an assembly published by NIST. The two phone screenshots were taken on a PC in phone layout.

## Machining lists

A machining list (“加工区” in the interface) holds the parts that go to one supplier with one process and one material. It is the panel on the right of the window, the same panel on the library page and the viewer page. Windows only.

1. **Create a list.** Click “新建” (New) and choose a process and a material. The name defaults to the process and becomes the folder name on export. You can have several lists, for example one for CNC machining and one for 3D printing.
2. **Add files from the library.** Drag a file onto a list, or right-click it and choose “加入加工区” (Add to list). Ctrl or Shift + click selects several files first. Adding only registers the file. It stays in its folder.

   ![Dragging a file from the library onto a list](docs/images/machining-add-file.png)

3. **Add parts from an assembly.** Open the assembly, then right-click a part in the tree or in the 3D view and choose “加入加工区”, or drag rows from the tree onto a list. Adding a sub-assembly adds each kind of part under it.

   ![Right-clicking a part in the assembly tree](docs/images/machining-add-part-menu.png)

4. **Fill in quantities and notes.** The quantity box is at the right of each row and defaults to 1. It is not filled in from how many times the part occurs in the assembly. Hover over a row to add a note such as surface finish or tolerances.
5. **Export.** Click “导出” (Export), tick the lists to export and choose a location. Parts from an assembly are extracted by reading that assembly again, which takes about a minute and a half for a 196 MB file, with progress and a cancel button.

   ![The export dialog: tick the lists and choose a location](docs/images/machining-export.png)

Each list becomes a folder with one STEP file per part and a `<list name> - BOM 表.xlsx` workbook. The workbook has one row per part: number, part name, STEP file name, source assembly, quantity, process, material, bounding-box size in millimeters, and note.

- If a folder with the same name already exists, the export goes to “name (2)”. The app never changes or deletes existing folders.
- Extracted parts are written in their own coordinate system, without colors.
- On export each part from an assembly is checked against the name, size and face count recorded when it was added. A part that no longer matches is skipped and listed in the result.
- The size of a library file is the bounding box of the whole file, an approximation marked “约”. The size of a part from an assembly is computed from the exact geometry.

## Controls

On Windows the view controls match the SolidWorks defaults:

| Action | Result |
| --- | --- |
| Drag with the middle button | Rotate |
| Ctrl + middle drag | Pan |
| Shift + middle drag, or scroll wheel | Zoom |
| Double-click the middle button, or F | Fit to window |
| Ctrl + 1 to 7 | Front, back, left, right, top, bottom, isometric |
| Click a part or a row in the tree | Select. Ctrl + click adds to the selection. A click passes through transparent parts; Shift + click selects one (on a phone, tap the same spot again) |
| Right-click | Menu: hide or show, isolate, make transparent or opaque, zoom to selection, add to a machining list, show all |
| Tab with the cursor over a part | Hide that part. Shift + Tab shows it again |
| Ctrl + Z, Ctrl + Y | Undo and redo hide, show, transparency and isolate |

On Android:

| Action | Result |
| --- | --- |
| Drag with one finger | Rotate |
| Drag with two fingers | Pan |
| Pinch | Zoom |
| Tap a part or a row in the tree | Select |
| Long-press a part | Add it to the selection, or remove it |

## Limitations

- The first open of a large file is slow. On a phone, a 112 MB file took about 47 seconds and a 309 MB file about 4 minutes, using about 3.6 GB of memory.
- The Android version has been tested on one phone only.
- Transparency stored in the file, layer colors and colors assigned to a single deep instance in an assembly are not read.
- Measurements on free-form surfaces and curved edges are approximations computed from the display mesh.

## Building and details

This page is a summary. The [Chinese README](README.md) is the complete documentation, including [build instructions](README.md#构建与运行).

The app is written in C++17 with OpenCASCADE 8.0.2 for STEP parsing and Qt 6.12.1 (Qt Quick) for the interface. The 3D view is a custom renderer on Qt's `QQuickRhiItem`, using Direct3D 11 on Windows and OpenGL ES on Android.

## License

The project's own code and documentation are released under the [MIT License](LICENSE).

Qt, OpenCASCADE and the other third-party software used by the app have their own licenses, which are outside the MIT License. See [packaging/第三方许可.txt](packaging/第三方许可.txt) (in Chinese).
