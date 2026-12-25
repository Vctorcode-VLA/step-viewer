// 测量结果的来源：“精确几何”或“近似值”的标签和说明，上方带留白。没有结果时不显示
import QtQuick
import StepViewer

Item {
    id: root

    required property MeasureTool measure
    readonly property bool approximate: measure.sourceKind === MeasureTool.Approximate

    visible: measure.sourceKind !== MeasureTool.NoResult
    implicitHeight: Theme.space8 + Math.max(tag.height, sourceText.height)

    Rectangle {
        id: tag
        y: Theme.space8 + (root.height - Theme.space8 - height) / 2
        width: tagText.implicitWidth + 2 * Theme.tagPadding
        height: Theme.tagHeight
        radius: height / 2
        color: root.approximate ? "transparent" : Theme.surface3
        border.width: root.approximate ? Theme.lineWidth : 0
        border.color: Theme.borderStrong

        AppText {
            id: tagText
            anchors.centerIn: parent
            text: root.approximate ? "近似值" : "精确几何"
            color: Theme.text2
            font.pixelSize: Theme.fontTiny
        }
    }
    AppText {
        id: sourceText
        anchors { left: tag.right; leftMargin: Theme.space8; right: parent.right }
        y: Theme.space8 + (root.height - Theme.space8 - height) / 2
        text: root.approximate ? "按显示用的网格计算，数值前有“≈”" : "按文件里的几何参数计算"
        wrapMode: Text.Wrap
        color: Theme.text3
        font.pixelSize: Theme.fontCaption
    }
}
