// 三维视图上的测量标记：折线、圆点、序号和数值标签。只画不接收鼠标和触摸，盖住视图也不影响悬停和单击
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import StepViewer

Item {
    id: root

    required property MeasureTool measure

    clip: true // 视图所在的容器不裁剪

    Repeater {
        model: root.measure.strokes

        delegate: Shape {
            id: stroke

            required property int kind
            required property var points
            readonly property bool isEdge: kind === MeasureTool.HoveredEdge || kind === MeasureTool.SelectedEdge
            readonly property bool isDashed: kind === MeasureTool.ExtensionLine || kind === MeasureTool.AxisLine

            preferredRendererType: Shape.CurveRenderer
            opacity: kind === MeasureTool.HoveredEdge ? Theme.measureHoverOpacity : 1

            ShapePath {
                strokeColor: stroke.kind === MeasureTool.DeltaXLine ? Theme.axisX
                             : stroke.kind === MeasureTool.DeltaYLine ? Theme.axisY
                             : stroke.kind === MeasureTool.DeltaZLine ? Theme.axisZ : Theme.accent
                strokeWidth: stroke.isEdge ? Theme.measureEdgeWidth
                             : stroke.isDashed ? Theme.guideWidth
                             : stroke.kind === MeasureTool.DimensionLine ? Theme.dimensionWidth
                                                                         : Theme.componentWidth
                fillColor: "transparent"
                capStyle: stroke.isDashed ? ShapePath.FlatCap : ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                strokeStyle: stroke.isDashed ? ShapePath.DashLine : ShapePath.SolidLine
                dashPattern: stroke.kind === MeasureTool.AxisLine ? Theme.axisDashes : Theme.extensionDashes

                PathPolyline { path: stroke.points }
            }
        }
    }

    Repeater {
        model: root.measure.dots

        delegate: Rectangle {
            required property real centerX
            required property real centerY
            required property bool hovered

            x: centerX - width / 2
            y: centerY - height / 2
            width: Theme.measureDotSize
            height: width
            radius: width / 2
            color: Theme.surface
            border.width: Theme.measureDotBorder
            border.color: Theme.accent
            opacity: hovered ? Theme.measureHoverOpacity : 1
        }
    }

    Repeater {
        model: root.measure.labels

        delegate: Rectangle {
            id: label

            required property int kind
            required property real anchorX
            required property real anchorY
            required property string text
            readonly property bool isBadge: kind === MeasureTool.NumberBadge

            // 主要结果的锚点是标签左边缘的中点，其余是中心
            x: kind === MeasureTool.OwnValueLabel ? anchorX : anchorX - width / 2
            y: anchorY - height / 2
            width: isBadge ? Theme.badgeSize : valueText.implicitWidth + 2 * Theme.valueLabelPadding
            height: isBadge ? Theme.badgeSize : Theme.valueLabelHeight
            radius: isBadge ? height / 2 : Theme.radiusControl
            color: isBadge ? Theme.accent : Theme.surface
            border.width: Theme.lineWidth
            border.color: isBadge ? Theme.surface : Theme.border

            AppText {
                id: valueText
                anchors.centerIn: parent
                text: label.text
                color: label.isBadge ? Theme.accentText
                       : label.kind === MeasureTool.DeltaXLabel ? Theme.axisX
                       : label.kind === MeasureTool.DeltaYLabel ? Theme.axisY
                       : label.kind === MeasureTool.DeltaZLabel ? Theme.axisZ : Theme.text
                font.pixelSize: label.isBadge ? Theme.fontTiny : Theme.fontMarkLabel
                font.weight: Font.DemiBold
                font.features: { "tnum": 1 } // 等宽数字
            }
        }
    }
}
