// 测量结果的一行：方向色块、名称、数值、单位；separator 为 true 时是分隔线。属性与 MeasureTool.results 的角色同名
import QtQuick
import StepViewer

Item {
    id: root

    required property bool separator
    required property string label
    required property string valueText
    required property string unit
    required property bool primary
    required property int direction
    // 名称和数值不叠在一起所需的宽度，分隔线为 0
    readonly property real neededWidth: separator ? 0 : labelText.x + labelText.implicitWidth + Theme.resultGap
                                                        + valueLabel.implicitWidth + Theme.resultGap
                                                        + Theme.resultUnitWidth

    implicitHeight: separator ? rule.height : primary ? Theme.resultPrimaryHeight : Theme.resultHeight

    MeasureSeparator {
        id: rule
        width: parent.width
        visible: root.separator
    }
    Rectangle {
        id: swatch
        anchors.verticalCenter: parent.verticalCenter
        visible: root.direction !== MeasureTool.NoDirection
        width: Theme.swatchSize
        height: width
        radius: Theme.swatchRadius
        color: root.direction === MeasureTool.DirectionX ? Theme.axisX
               : root.direction === MeasureTool.DirectionY ? Theme.axisY : Theme.axisZ
    }
    AppText {
        id: labelText
        anchors.verticalCenter: parent.verticalCenter
        x: root.direction !== MeasureTool.NoDirection ? Theme.swatchSize + Theme.swatchGap : 0
        visible: !root.separator
        text: root.label
        color: Theme.text2
    }
    AppText {
        id: valueLabel
        anchors { right: unitText.left; rightMargin: Theme.resultGap; baseline: labelText.baseline }
        visible: !root.separator
        text: root.valueText
        font.pixelSize: root.primary ? Theme.fontResultPrimary : Theme.fontBody
        font.weight: root.primary ? Font.DemiBold : Font.Medium
        font.features: { "tnum": 1 } // 等宽数字
    }
    AppText {
        id: unitText
        anchors { right: parent.right; baseline: labelText.baseline }
        visible: !root.separator
        width: Theme.resultUnitWidth
        text: root.unit
        color: Theme.text3
        font.pixelSize: Theme.fontCaption
    }
}
