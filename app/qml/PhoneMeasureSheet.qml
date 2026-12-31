// 手机的测量面板：标题行、所选对象、距离方式、结果、数值的来源和下一步的提示。高度不够时标题下面的部分上下滑
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Rectangle {
    id: root

    required property MeasureTool measure
    property bool landscape: false // 横屏时在左边一列里：所选对象排一列，结果的两列靠得近些
    property bool topLineShown: true // 在一列的最上面时不要分隔线
    readonly property int columnSpacing: landscape ? Theme.space16 : Theme.measureColumnSpacing

    implicitHeight: header.y + header.height + content.height + Theme.space12
    color: Theme.surface

    MouseArea {
        anchors.fill: parent
        z: -1
    }

    Rectangle {
        width: parent.width
        height: Theme.lineWidth
        visible: root.topLineShown
        color: Theme.border
    }

    Item {
        id: header
        anchors { left: parent.left; leftMargin: Theme.space16; right: parent.right; rightMargin: Theme.space4 }
        y: root.topLineShown ? Theme.lineWidth : 0
        height: Theme.touchHeight

        AppIcon {
            id: titleIcon
            anchors.verticalCenter: parent.verticalCenter
            name: "measure"
            size: Theme.measureTitleIconSize
            color: Theme.accent
        }
        AppText {
            anchors { left: titleIcon.right; leftMargin: Theme.space8; verticalCenter: parent.verticalCenter }
            text: "测量"
            font.weight: Font.DemiBold
        }
        IconButton {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            iconName: "close"
            tip: "关闭测量"
            onClicked: root.measure.active = false
        }
    }

    Flickable {
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom }
        contentHeight: content.height + Theme.space12
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollThumb {}

        Column {
            id: content
            x: Theme.space16
            width: root.width - 2 * Theme.space16

            Grid {
                id: picks
                columns: root.landscape || root.measure.pickCount < 2 ? 1 : 2 // 只选了一个时名称用整行
                columnSpacing: root.columnSpacing

                Repeater {
                    model: root.measure.picks

                    delegate: MeasurePickLine {
                        width: (content.width - (picks.columns - 1) * picks.columnSpacing) / picks.columns
                    }
                }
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

            // 主要的一项和分隔线各占一行，其余排两列。每一项外面套一个比它宽一个列间距（整行的）或
            // 半个列间距（半行的）的格子，Flow 的宽度相应多出一个列间距
            Flow {
                id: resultFlow

                readonly property real halfWidth: (content.width - root.columnSpacing) / 2
                property int revision: 0 // 结果的行增减时加一，让下面的判断重新算
                // 任何一项比半行宽，整个结果区改成一列
                readonly property bool singleColumn: {
                    const changes = revision
                    for (let i = 0; i < results.count; ++i) {
                        const cell = results.itemAt(i)
                        if (cell && cell.neededWidth > halfWidth)
                            return true
                    }
                    return false
                }

                width: content.width + root.columnSpacing

                Repeater {
                    id: results
                    model: root.measure.results
                    onItemAdded: resultFlow.revision++
                    onItemRemoved: resultFlow.revision++

                    delegate: Item {
                        id: cell

                        required property bool separator
                        required property string label
                        required property string valueText
                        required property string unit
                        required property bool primary
                        required property int direction
                        readonly property bool wholeRow: separator || primary || resultFlow.singleColumn
                        readonly property alias neededWidth: line.neededWidth

                        width: wholeRow ? resultFlow.width : resultFlow.width / 2
                        height: line.height

                        MeasureResultLine {
                            id: line
                            width: cell.wholeRow ? content.width : resultFlow.halfWidth
                            separator: cell.separator
                            label: cell.label
                            valueText: cell.valueText
                            unit: cell.unit
                            primary: cell.primary
                            direction: cell.direction
                        }
                    }
                }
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
}
