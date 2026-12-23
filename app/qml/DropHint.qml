// 文件拖进窗口时盖在内容区上的提示
import QtQuick
import QtQuick.Shapes
import StepViewer

Rectangle {
    id: root

    property string targetName

    radius: Theme.radiusCard
    color: Theme.accentDrop

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: Theme.accent
            strokeWidth: Theme.dropBorder
            strokeStyle: ShapePath.DashLine
            dashPattern: [3, 2]
            fillColor: "transparent"

            PathRectangle {
                x: Theme.dropBorder / 2
                y: Theme.dropBorder / 2
                width: root.width - Theme.dropBorder
                height: root.height - Theme.dropBorder
                radius: Theme.radiusCard
            }
        }
    }

    Column {
        anchors.centerIn: parent
        spacing: Theme.space6

        AppIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: "import"
            size: Theme.iconDrop
            color: Theme.accent
        }
        AppText {
            anchors.horizontalCenter: parent.horizontalCenter
            topPadding: Theme.space6
            text: `松开以导入到${root.targetName}`
            font.pixelSize: Theme.fontTitle
            font.weight: Font.DemiBold
        }
        AppText {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "支持 .step 和 .stp"
            color: Theme.text2
        }
    }
}
