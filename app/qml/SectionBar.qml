// 剖切时浮在视图工具条下面的剖切条：方向、反向、滑块、数值框、关闭
import QtQuick
import StepViewer

Rectangle {
    id: root

    required property ModelViewportItem viewport
    readonly property bool editing: field.activeFocus // 数值框有焦点
    property string shownText // 数值框里应当显示的当前位置；框里的文字与它不同就是还没确认
    signal editingFinished() // 焦点应离开数值框

    // 小数点固定，不随系统区域设置
    function format(position) {
        const text = position.toFixed(2)
        return text === "-0.00" ? "0.00" : text
    }

    // 显示当前位置，框里没确认的文字随之丢弃
    function showPosition() {
        shownText = format(viewport.sectionPosition)
        field.text = shownText
    }

    // 确认框里的文字：超出范围的值由视图夹住，不是数字时恢复原值。没改过时不写，免得位置被舍入到两位小数
    function commit() {
        const text = field.text.trim()
        if (field.text !== shownText && text.length > 0 && !isNaN(Number(text)))
            viewport.sectionPosition = Number(text)
        showPosition()
    }

    // 去动条上的其他控件之前
    function finishEditing() {
        showPosition()
        editingFinished()
    }

    function step(millimeters) {
        commit()
        viewport.sectionPosition += millimeters
    }

    implicitWidth: row.width + Theme.space10 + Theme.lineWidth + Theme.space6
    implicitHeight: row.height + 2 * Theme.space6
    radius: Theme.radiusCard
    color: Theme.surface
    border.width: Theme.lineWidth
    border.color: Theme.border

    Component.onCompleted: showPosition()
    onVisibleChanged: {
        if (!visible) {
            showPosition()
            field.focus = false // 看不见的框不能继续接收按键
        }
    }

    Connections {
        target: root.viewport
        function onSectionChanged() {
            if (field.text === root.shownText)
                root.showPosition()
        }
    }

    DropShadow {}

    Row {
        id: row
        x: Theme.space10 + Theme.lineWidth
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.space8

        AppIcon {
            anchors.verticalCenter: parent.verticalCenter
            name: "section"
            color: Theme.accent
        }
        SegmentedControl {
            anchors.verticalCenter: parent.verticalCenter
            compact: true
            options: [
                { value: String(ModelViewportItem.SectionX), label: "X" },
                { value: String(ModelViewportItem.SectionY), label: "Y" },
                { value: String(ModelViewportItem.SectionZ), label: "Z" }
            ]
            value: String(root.viewport.sectionAxis)
            onPicked: value => {
                root.finishEditing()
                root.viewport.sectionAxis = Number(value)
            }
        }
        IconButton {
            size: Theme.smallButtonHeight
            iconName: "flip"
            iconColor: Theme.text
            engaged: root.viewport.sectionFlipped
            tip: "反向"
            onClicked: {
                root.finishEditing()
                root.viewport.sectionFlipped = !root.viewport.sectionFlipped
            }
        }
        PositionSlider {
            from: root.viewport.sectionMinimum
            to: root.viewport.sectionMaximum
            value: root.viewport.sectionPosition
            onMoved: position => {
                root.finishEditing()
                root.viewport.sectionPosition = position
            }
        }
        InputField {
            id: field
            width: Theme.numberBoxWidth
            implicitHeight: Theme.smallButtonHeight
            rightPadding: unit.width + unit.anchors.rightMargin + Theme.unitGap
            horizontalAlignment: TextInput.AlignRight
            font.features: { "tnum": 1 } // 等宽数字

            onActiveFocusChanged: {
                if (activeFocus)
                    return
                // 点到别处按确认处理；因为剖切条收起而失去焦点时放弃
                if (root.visible)
                    root.commit()
                else
                    root.showPosition()
            }
            Keys.onReturnPressed: {
                root.commit()
                root.editingFinished()
            }
            Keys.onEnterPressed: {
                root.commit()
                root.editingFinished()
            }
            Keys.onEscapePressed: root.finishEditing()
            Keys.onUpPressed: root.step(1)
            Keys.onDownPressed: root.step(-1)

            AppText {
                id: unit
                anchors { right: parent.right; rightMargin: Theme.space8 + Theme.lineWidth; verticalCenter: parent.verticalCenter }
                text: "mm"
                color: Theme.text3
                font.pixelSize: Theme.fontSmall
            }
        }
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.lineWidth
            height: Theme.separatorHeight
            color: Theme.border
        }
        IconButton {
            size: Theme.smallButtonHeight
            iconName: "close"
            iconColor: Theme.text
            tip: "关闭剖切"
            onClicked: {
                root.finishEditing()
                root.viewport.sectionEnabled = false
            }
        }
    }
}
