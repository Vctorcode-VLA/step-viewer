// 线性图标：24 格、圆头圆角，路径取自效果图（圆、矩形、椭圆换成等价的路径）
import QtQuick
import QtQuick.Shapes
import StepViewer

Item {
    id: root

    property string name
    property color color: Theme.text2
    property int size: Theme.iconSize

    readonly property var paths: ({
        "folder": "M3 7.5a2 2 0 0 1 2-2h4l2 2.5h8a2 2 0 0 1 2 2V17a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z",
        "eye": "M2.5 12s3.5-6.5 9.5-6.5S21.5 12 21.5 12s-3.5 6.5-9.5 6.5S2.5 12 2.5 12z M9.2 12a2.8 2.8 0 1 0 5.6 0a2.8 2.8 0 1 0 -5.6 0z",
        "eye-off": "M4 4l16 16M9.9 5.8a9.6 9.6 0 0 1 2.1-.3c6 0 9.5 6.5 9.5 6.5a17 17 0 0 1-2.9 3.7M6.3 7.6A16.6 16.6 0 0 0 2.5 12s3.5 6.5 9.5 6.5c1.5 0 2.8-.4 4-1M9.9 9.9a2.8 2.8 0 0 0 4 4",
        "assembly": "M12 3l4 2.2v4.6L12 12 8 9.8V5.2zM7.5 12l4 2.2v4.6l-4 2.2-4-2.2v-4.6zM16.5 12l4 2.2v4.6l-4 2.2-4-2.2v-4.6z",
        "panel": "M5.5 5h13a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2h-13a2 2 0 0 1-2-2V7a2 2 0 0 1 2-2z M9.5 5v14",
        "panel-right": "M5.5 5h13a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2h-13a2 2 0 0 1-2-2V7a2 2 0 0 1 2-2z M14.5 5v14",
        "isolate": "M8.8 12a3.2 3.2 0 1 0 6.4 0a3.2 3.2 0 1 0 -6.4 0z M12 3v3M12 18v3M3 12h3M18 12h3",
        "zoom-sel": "M4.5 11a6.5 6.5 0 1 0 13 0a6.5 6.5 0 1 0 -13 0z M16 16l4.5 4.5 M9.5 8.5h3a1 1 0 0 1 1 1v3a1 1 0 0 1-1 1h-3a1 1 0 0 1-1-1v-3a1 1 0 0 1 1-1z",
        "transparent": "M5 8.5V7a2 2 0 0 1 2-2h1.5M15.5 5H17a2 2 0 0 1 2 2v1.5M19 15.5V17a2 2 0 0 1-2 2h-1.5M8.5 19H7a2 2 0 0 1-2-2v-1.5M11 5h2M11 19h2M5 11v2M19 11v2",
        "opaque": "M7 5h10a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V7a2 2 0 0 1 2-2z",
        "palette": "M12 3.5a8.5 8.5 0 1 0 0 17c1.1 0 1.8-.8 1.8-1.7 0-.5-.2-.9-.5-1.2-.3-.3-.4-.7-.4-1.1 0-.9.8-1.6 1.7-1.6h1.9a4 4 0 0 0 4-4C20.5 6.9 16.7 3.5 12 3.5z M8 10.5h.01M11 7.5h.01M15 8h.01",
        "folder-plus": "M3 7.5a2 2 0 0 1 2-2h4l2 2.5h8a2 2 0 0 1 2 2V17a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z M12 11v5M9.5 13.5h5",
        "move": "M3 7.5a2 2 0 0 1 2-2h4l2 2.5h8a2 2 0 0 1 2 2V17a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z M9 13.5h6M13 11.5l2 2-2 2",
        "chev-right": "M9 6l6 6-6 6",
        "chev-down": "M6 9l6 6 6-6",
        "chev-up": "M6 15l6-6 6 6",
        "plus": "M12 5v14M5 12h14",
        "search": "M4.5 11a6.5 6.5 0 1 0 13 0a6.5 6.5 0 1 0 -13 0z M16 16l4.5 4.5",
        "grid": "M5.5 4h3.5a1.5 1.5 0 0 1 1.5 1.5v3.5a1.5 1.5 0 0 1-1.5 1.5h-3.5a1.5 1.5 0 0 1-1.5-1.5v-3.5a1.5 1.5 0 0 1 1.5-1.5z M15 4h3.5a1.5 1.5 0 0 1 1.5 1.5v3.5a1.5 1.5 0 0 1-1.5 1.5h-3.5a1.5 1.5 0 0 1-1.5-1.5v-3.5a1.5 1.5 0 0 1 1.5-1.5z M5.5 13.5h3.5a1.5 1.5 0 0 1 1.5 1.5v3.5a1.5 1.5 0 0 1-1.5 1.5h-3.5a1.5 1.5 0 0 1-1.5-1.5v-3.5a1.5 1.5 0 0 1 1.5-1.5z M15 13.5h3.5a1.5 1.5 0 0 1 1.5 1.5v3.5a1.5 1.5 0 0 1-1.5 1.5h-3.5a1.5 1.5 0 0 1-1.5-1.5v-3.5a1.5 1.5 0 0 1 1.5-1.5z",
        "list": "M9 6h11M9 12h11M9 18h11M4.5 6h.01M4.5 12h.01M4.5 18h.01",
        "sort": "M7 5v14M7 19l-3-3M7 19l3-3M17 19V5M17 5l-3 3M17 5l3 3",
        "import": "M12 4v11M12 15l-4-4M12 15l4-4M4 16v2a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-2",
        "export": "M12 15V4M12 4l-4 4M12 4l4 4M4 16v2a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-2",
        "more": "M6 12h.01M12 12h.01M18 12h.01",
        "settings": "M4 7h8M18 7h2M4 17h2M12 17h8 M12.5 7a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0 -5 0z M6.5 17a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0 -5 0z",
        "back": "M19 12H5M5 12l6-6M5 12l6 6",
        "fit": "M4 9V6a2 2 0 0 1 2-2h3M15 4h3a2 2 0 0 1 2 2v3M20 15v3a2 2 0 0 1-2 2h-3M9 20H6a2 2 0 0 1-2-2v-3 M10 9h4a1 1 0 0 1 1 1v4a1 1 0 0 1-1 1h-4a1 1 0 0 1-1-1v-4a1 1 0 0 1 1-1z",
        "cube": "M12 3l8 4.5v9L12 21l-8-4.5v-9zM12 12l8-4.5M12 12L4 7.5M12 12v9",
        "box": "M4 8l8-4 8 4v8l-8 4-8-4zM4 8l8 4 8-4M12 12v8",
        "trash": "M4 7h16M9 7V5a1 1 0 0 1 1-1h4a1 1 0 0 1 1 1v2M6 7l1 12a2 2 0 0 0 2 2h6a2 2 0 0 0 2-2l1-12M10 11v6M14 11v6",
        "pencil": "M4 20h4L19 9l-4-4L4 16zM13.5 6.5l4 4",
        "close": "M6 6l12 12M18 6L6 18",
        "section": "M12 5H6a2 2 0 0 0-2 2v10a2 2 0 0 0 2 2h6M12 2.5v19M4.6 12.4l6.2-6.2M4.6 17.6l6.6-6.6M8.2 18.8l3-3M16 5h2a2 2 0 0 1 2 2v1.5M20 15.5V17a2 2 0 0 1-2 2h-2",
        "flip": "M12 3.5v17M8.5 8.5H3.5M3.5 8.5L6 6M3.5 8.5L6 11M15.5 15.5h5M20.5 15.5L18 13M20.5 15.5L18 18",
        "measure": "M3.5 16.5l13-13 4 4-13 13zM6.75 13.25l1.4 1.4M10 10l1.4 1.4M13.25 6.75l1.4 1.4",
        "undo": "M9 14L4 9l5-5M4 9h10.5a5.5 5.5 0 0 1 0 11H11",
        "redo": "M15 14l5-5-5-5M20 9H9.5a5.5 5.5 0 0 0 0 11H13",
        "warn": "M12 4l9 16H3zM12 10v4.5M12 17.5h.01",
        "check": "M5 12.5l4.5 4.5L19 7",
        "storage": "M5 6a7 3 0 1 0 14 0a7 3 0 1 0 -14 0z M5 6v12c0 1.7 3.1 3 7 3s7-1.3 7-3V6M5 12c0 1.7 3.1 3 7 3s7-1.3 7-3"
    })

    implicitWidth: size
    implicitHeight: size

    Shape {
        // 按 24 格绘制后整体缩放，线宽随之缩放
        width: 24
        height: 24
        anchors.centerIn: parent
        scale: root.size / 24
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: root.color
            strokeWidth: root.name === "more" ? Theme.iconDotStroke : Theme.iconStroke
            fillColor: root.name === "opaque" ? root.color : "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin

            PathSvg { path: root.paths[root.name] ?? "" }
        }
    }
}
