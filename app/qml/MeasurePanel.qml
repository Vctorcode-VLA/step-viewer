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

    component Separator: Item {
        width: parent.width
        height: Theme.lineWidth + 2 * Theme.space8

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: Theme.lineWidth
            color: Theme.border
        }
    }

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

            delegate: Item {
                id: pick

                required property int number
                required property string kindName
                required property string partName

                width: content.width
                height: Theme.measureRowHeight

                Rectangle {
                    id: numberDot
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.badgeSize
                    height: width
                    radius: width / 2
                    color: Theme.accent

                    AppText {
                        anchors.centerIn: parent
                        text: pick.number
                        color: Theme.accentText
                        font.pixelSize: Theme.fontTiny
                        font.weight: Font.DemiBold
                    }
                }
                AppText {
                    id: kindText
                    anchors { left: numberDot.right; leftMargin: Theme.space8; verticalCenter: parent.verticalCenter }
                    text: pick.kindName
                    font.weight: Font.DemiBold
                }
                AppText {
                    anchors {
                        left: kindText.right
                        leftMargin: Theme.space8
                        right: parent.right
                        verticalCenter: parent.verticalCenter
                    }
                    text: pick.partName
                    color: Theme.text2
                    elide: Text.ElideRight
                }
            }
        }

        Separator { visible: results.count > 0 }

        Repeater {
            id: results
            model: root.measure.results

            delegate: Item {
                id: result

                required property bool separator
                required property string label
                required property string valueText
                required property string unit
                required property bool primary
                required property int direction

                width: content.width
                height: separator ? rule.height : primary ? Theme.resultPrimaryHeight : Theme.resultHeight

                Separator {
                    id: rule
                    visible: result.separator
                }
                Rectangle {
                    id: swatch
                    anchors.verticalCenter: parent.verticalCenter
                    visible: result.direction !== MeasureTool.NoDirection
                    width: Theme.swatchSize
                    height: width
                    radius: Theme.swatchRadius
                    color: result.direction === MeasureTool.DirectionX ? Theme.axisX
                           : result.direction === MeasureTool.DirectionY ? Theme.axisY : Theme.axisZ
                }
                AppText {
                    id: labelText
                    anchors.verticalCenter: parent.verticalCenter
                    x: swatch.visible ? Theme.swatchSize + Theme.swatchGap : 0
                    visible: !result.separator
                    text: result.label
                    color: Theme.text2
                }
                AppText {
                    anchors { right: unitText.left; rightMargin: Theme.resultGap; baseline: labelText.baseline }
                    visible: !result.separator
                    text: result.valueText
                    font.pixelSize: result.primary ? Theme.fontTitle : Theme.fontBody
                    font.weight: result.primary ? Font.DemiBold : Font.Medium
                    font.features: { "tnum": 1 } // 等宽数字
                }
                AppText {
                    id: unitText
                    anchors { right: parent.right; baseline: labelText.baseline }
                    visible: !result.separator
                    width: Theme.resultUnitWidth
                    text: result.unit
                    color: Theme.text3
                    font.pixelSize: Theme.fontSmall
                }
            }
        }

        // 来源
        Item {
            id: source
            readonly property bool approximate: root.measure.sourceKind === MeasureTool.Approximate

            visible: root.measure.sourceKind !== MeasureTool.NoResult
            width: parent.width
            height: Theme.space8 + Math.max(tag.height, sourceText.height)

            Rectangle {
                id: tag
                y: Theme.space8 + (source.height - Theme.space8 - height) / 2
                width: tagText.implicitWidth + 2 * Theme.tagPadding
                height: Theme.tagHeight
                radius: height / 2
                color: source.approximate ? "transparent" : Theme.surface3
                border.width: source.approximate ? Theme.lineWidth : 0
                border.color: Theme.borderStrong

                AppText {
                    id: tagText
                    anchors.centerIn: parent
                    text: source.approximate ? "近似值" : "精确几何"
                    color: Theme.text2
                    font.pixelSize: Theme.fontTiny
                }
            }
            AppText {
                id: sourceText
                anchors { left: tag.right; leftMargin: Theme.space8; right: parent.right }
                y: Theme.space8 + (source.height - Theme.space8 - height) / 2
                text: source.approximate ? "按显示用的网格计算，数值前有“≈”" : "按文件里的几何参数计算"
                wrapMode: Text.Wrap
                color: Theme.text3
                font.pixelSize: Theme.fontSmall
            }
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
