# STEP Viewer

[中文](README.md) | English

A free, open-source, offline viewer for STEP files (.step, .stp) on Windows and Android. A 196 MB assembly opens in about one minute the first time and in about two seconds after that. It has an assembly tree, hide and isolate, a section view, and measurement. Files are processed on your device only: nothing is uploaded and no account is needed.

![Viewer: assembly tree on the left, 3D view on the right](docs/images/viewer-assembly.png)

> The interface is in Chinese only for now. The screenshots show what it looks like.

## Download

Get the files from the [latest release](https://github.com/Vctorcode-VLA/step-viewer/releases/latest):

| Platform | Which asset | Requires | How to run |
| --- | --- | --- | --- |
| Windows | The zip whose name ends with “（Windows）” | 64-bit Windows 10 or 11 | Unzip the whole folder, then double-click `启动 STEP 查看器.bat` |
| Android | The apk | Android 9 or later, 64-bit (arm64) phone | Open the apk on the phone to install it |

- The Windows build is not code-signed. On first run Windows may show “Windows protected your PC”: click “More info”, then “Run anyway”.
- The Android app is not on any app store. Android will ask you to allow installing unknown apps and may warn that the app has not been scanned.
- The target is files up to 300 MB. The only real-world files tested so far are assemblies exported from SolidWorks. If a file fails to open or looks wrong, please report it in [Issues](https://github.com/Vctorcode-VLA/step-viewer/issues).

## Features

- **File library.** Imported files are copied into a data folder and organized in nested folders, with thumbnails, rename, move, delete, search and sort. Light and dark themes.
- **Large files.** Opening shows the current step and progress and can be cancelled. Parts are meshed in parallel on all CPU cores.
- **Cache.** Parsed results are cached, so reopening the same file takes about two seconds. The cache follows the file's content, so renaming or moving the file keeps it valid.
- **Assembly tree.** Lists sub-assemblies and parts by level. Select, hide, isolate and search parts, or click them in the 3D view. Hide and isolate can be undone and redone.
- **Section view.** Cuts the model with one plane perpendicular to the X, Y or Z axis. Cut faces are capped in each part's color.
- **Measurement.** Pick faces, edges and vertices to get diameter, distance, center distance, angle, and the X, Y and Z components of a distance, in millimeters. On Windows, distances to circles and arcs can be switched between center, minimum and maximum. Each result is marked as exact geometry or as an approximation.
- **Colors.** Parts use the colors stored in the STEP file, or a fixed palette when the file has none. One click switches to a distinct color per part.
- **Android.** Same features as the Windows version in a phone layout, portrait and landscape. STEP files can be opened from other apps. The app requests no permissions and does not use the network.

| Section view | Measurement |
| --- | --- |
| ![Section view: one plane cutting an assembly](docs/images/viewer-section.png) | ![Measurement: center distance between two cylinders, marked as exact geometry](docs/images/viewer-measure.png) |

| File library | Phone layout |
| --- | --- |
| ![File library: folders and files with thumbnails](docs/images/library.png) | ![Phone layout: file library and viewer](docs/images/phone-layout.png) |

The models in the screenshots come from the public [NIST MBE PMI test models](https://www.nist.gov/ctl/smart-connected-systems-division/smart-connected-manufacturing-systems-group/mbe-pmi-0). The box assembly is an arrangement of four of those parts made for illustration, not an assembly published by NIST. The two phone screenshots were taken on a PC in phone layout.

## Controls

On Windows the view controls match the SolidWorks defaults:

| Action | Result |
| --- | --- |
| Drag with the middle button | Rotate |
| Ctrl + middle drag | Pan |
| Shift + middle drag, or scroll wheel | Zoom |
| Double-click the middle button, or F | Fit to window |
| Ctrl + 1 to 7 | Front, back, left, right, top, bottom, isometric |
| Click a part or a row in the tree | Select. Ctrl + click adds to the selection |
| Right-click | Menu: hide or show, isolate, zoom to selection, show all |
| Tab with the cursor over a part | Hide that part. Shift + Tab shows it again |
| Ctrl + Z, Ctrl + Y | Undo and redo hide, show and isolate |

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
- Transparency, layer colors and colors assigned to a single deep instance in an assembly are not read.
- Measurements on free-form surfaces and curved edges are approximations computed from the display mesh.

## Building and details

This page is a summary. The [Chinese README](README.md) is the complete documentation, including [build instructions](README.md#构建与运行).

The app is written in C++17 with OpenCASCADE 8.0.2 for STEP parsing and Qt 6.12.1 (Qt Quick) for the interface. The 3D view is a custom renderer on Qt's `QQuickRhiItem`, using Direct3D 11 on Windows and OpenGL ES on Android.

## License

The project's own code and documentation are released under the [MIT License](LICENSE).

Qt, OpenCASCADE and the other third-party software used by the app have their own licenses, which are outside the MIT License. See [packaging/第三方许可.txt](packaging/第三方许可.txt) (in Chinese).
