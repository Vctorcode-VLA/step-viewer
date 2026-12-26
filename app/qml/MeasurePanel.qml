// 测量时浮在视图右上角的面板：所选对象、结果、数值的来源和下一步的提示
pragma ComponentBehavior: Bound

import QtQuick
import StepViewer

Rectangle {
    id: root

    required property MeasureTool measure

    implicitWidth: Theme.measurePanelWidth
    implicitHeight: content.height + 2 * content.y
    radius: Theme.radiusCard
    color: Theme.surface
    border.width: Theme.lineWidth
    border.color: Theme.border

    DropShadow {}

    Column {
        id: content
        x: Theme.measurePanelPadding + Theme.lineWidth
        y: x
        width: root.width - 2 * x

        Item {
            width: parent.width
            height: Theme.measureRowHeight

            AppIcon {
                id: titleIcon
                anchors.verticalCenter: parent.verticalCenter
                name: "measure"
                color: Theme.accent
            }
            AppText {
                anchors { left: titleIcon.right; leftMargin: Theme.space8; verticalCenter: parent.verticalCenter }
                text: "测量"
                font.weight: Font.DemiBold
            }
            IconButton {
                anchors { right: parent.right; rightMargin: -Theme.space4; verticalCenter: parent.verticalCenter }
                size: Theme.smallButtonHeight
                iconName: "close"
                iconColor: Theme.text
                tip: "退出测量（Esc）"
                onClicked: root.measure.active = false
            }
        }
        Item {
            width: parent.width
            height: Theme.space8
        }

        Repeater {
            model: root.measure.picks

            delegate: MeasurePickLine { width: content.width }
        }

        MeasureSeparator {
            width: parent.width
            visible: results.count > 0
        }

        // 圆、圆弧和平行的圆柱面之间量哪一种距离。SegmentedControl 的 value 是字符串
        SegmentedControl {
            visible: root.measure.hasDistanceModes
            width: parent.width
            fillWidth: true
            options: [
                { value: String(MeasureTool.CenterDistance), label: "中心距离" },
                { value: String(MeasureTool.MinimumDistance), label: "最小距离" },
                { value: String(MeasureTool.MaximumDistance), label: "最大距离" }
            ]
            value: String(root.measure.distanceMode)
            onPicked: value => root.measure.distanceMode = Number(value)
        }
        Item {
            visible: root.measure.hasDistanceModes
            width: parent.width
            height: Theme.space4
        }
        AppText {
            visible: root.measure.distanceNote !== ""
            width: parent.width
            text: root.measure.distanceNote
            wrapMode: Text.Wrap
            lineHeightMode: Text.FixedHeight
            lineHeight: Theme.hintLine
            color: Theme.text3
            font.pixelSize: Theme.fontSmall
        }

        Repeater {
            id: results
            model: root.measure.results

            delegate: MeasureResultLine { width: content.width }
        }

        MeasureSourceLine {
            width: parent.width
            measure: root.measure
        }

        // 下一步的提示
        Item {
            id: hint
            // 紧接标题行时不再另留空
            readonly property int gap: root.measure.pickCount > 0 ? Theme.space8 : 0

            visible: root.measure.pickCount < 2
            width: parent.width
            height: gap + hintText.height

            AppText {
                id: hintText
                y: hint.gap
                width: parent.width
                text: root.measure.pickCount === 0 ? "在模型上点选面、边或顶点。"
                                                   : "再选一个对象，可以量两者之间的距离和夹角。"
                wrapMode: Text.Wrap
                lineHeightMode: Text.FixedHeight
                lineHeight: Theme.hintLine
                color: Theme.text3
                font.pixelSize: Theme.fontSmall
            }
        }
    }
}
