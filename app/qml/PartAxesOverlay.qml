// 选中零件自身的坐标系：原点处带箭头的 X、Y、Z 三根轴。只画不接收鼠标和触摸
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import StepViewer

Item {
    id: root

    required property ModelViewportItem viewport

    readonly property var directions: viewport.selectionAxesDirections
    // 从远到近画三根轴，近的盖住远的
    readonly property var order: [0, 1, 2].sort((a, b) => directions[a].z - directions[b].z)
    readonly property color haloColor: Qt.alpha(Theme.surface, Theme.axesHaloOpacity)

    // 一根轴的线和箭头。halo 为 true 时画垫在下面的那一层
    component Axis: Item {
        id: axisItem

        required property int axis
        property bool halo: false

        readonly property vector3d direction: root.directions[axis]
        readonly property real screenLength: Math.hypot(direction.x, direction.y) // 单位长度在屏幕上剩多少
        readonly property real length: Theme.axesLength * screenLength
        readonly property point unit: screenLength > 0 ? Qt.point(direction.x / screenLength,
                                                                  direction.y / screenLength)
                                                       : Qt.point(0, 0)
        readonly property point tip: Qt.point(unit.x * length, unit.y * length)
        readonly property point base: Qt.point(tip.x - unit.x * Theme.axesArrowLength,
                                               tip.y - unit.y * Theme.axesArrowLength)
        readonly property point wing: Qt.point(-unit.y * Theme.axesArrowWidth / 2,
                                               unit.x * Theme.axesArrowWidth / 2)
        readonly property color axisColor: axis === 0 ? Theme.axisX : axis === 1 ? Theme.axisY : Theme.axisZ

        // 几乎正对或背对屏幕、长度放不下箭头时整根不画
        visible: length > Theme.axesArrowLength

        Shape {
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: axisItem.halo ? root.haloColor : axisItem.axisColor
                strokeWidth: axisItem.halo ? Theme.axesLineHaloWidth : Theme.axesLineWidth
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap

                PathPolyline { path: [Qt.point(0, 0), axisItem.base] }
            }
            ShapePath {
                strokeColor: axisItem.halo ? root.haloColor : "transparent"
                strokeWidth: axisItem.halo ? Theme.axesArrowHaloWidth : 0
                fillColor: axisItem.halo ? root.haloColor : axisItem.axisColor
                joinStyle: ShapePath.RoundJoin

                PathPolyline {
                    path: [axisItem.tip,
                        Qt.point(axisItem.base.x + axisItem.wing.x, axisItem.base.y + axisItem.wing.y),
                        Qt.point(axisItem.base.x - axisItem.wing.x, axisItem.base.y - axisItem.wing.y),
                        axisItem.tip]
                }
            }
        }

        AppText {
            visible: !axisItem.halo // 字母的底色描边由 Text 自己画
            // 取整：原点已经在整像素上，字母落在半个像素上会发虚
            x: Math.round(axisItem.tip.x + axisItem.unit.x * Theme.axesLetterGap - width / 2)
            y: Math.round(axisItem.tip.y + axisItem.unit.y * Theme.axesLetterGap - height / 2)
            text: "XYZ".charAt(axisItem.axis)
            color: axisItem.axisColor
            style: Text.Outline
            styleColor: root.haloColor
            font.pixelSize: Theme.axesFontSize
            font.weight: Font.Bold
        }
    }

    Item {
        x: Math.round(root.viewport.selectionAxesOrigin.x)
        y: Math.round(root.viewport.selectionAxesOrigin.y)

        // 先画全部底色描边，再画全部轴：原点附近一根轴的描边不会切断另一根
        Repeater {
            model: 3

            delegate: Axis {
                required property int index
                axis: root.order[index]
                halo: true
            }
        }
        Repeater {
            model: 3

            delegate: Axis {
                required property int index
                axis: root.order[index]
            }
        }

        Rectangle {
            x: -width / 2
            y: -height / 2
            width: 2 * Theme.axesOriginRadius
            height: width
            radius: width / 2
            color: Theme.surface
            border.width: Theme.axesOriginBorder
            border.color: Theme.text2
        }
    }
}
