// 剖切位置的数值框，带单位。回车或点别处确认，Esc 放弃，上下键移动 1 毫米
import QtQuick
import StepViewer

Item {
    id: root

    required property ModelViewportItem viewport
    required property bool barVisible // 所在的剖切条是否显示着
    readonly property bool editing: field.activeFocus // 数值框有焦点
    property string shownText // 应当显示的当前位置；框里的文字与它不同就是还没确认
    signal editingEnded() // 焦点应离开数值框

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
        editingEnded()
    }

    function step(millimeters) {
        commit()
        viewport.sectionPosition += millimeters
    }

    implicitWidth: Theme.numberBoxWidth
    implicitHeight: Theme.compactControlHeight

    Component.onCompleted: showPosition()
    onBarVisibleChanged: {
        if (!barVisible) {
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

    InputField {
        id: field
        anchors.fill: parent
        leftPadding: Theme.space8
        rightPadding: unit.width + unit.anchors.rightMargin + Theme.unitGap
        horizontalAlignment: TextInput.AlignRight
        inputMethodHints: Theme.phone ? Qt.ImhFormattedNumbersOnly : Qt.ImhNone
        font.features: { "tnum": 1 } // 等宽数字

        onActiveFocusChanged: {
            if (activeFocus)
                return
            // 点到别处按确认处理；因为剖切条收起而失去焦点时放弃
            if (root.barVisible)
                root.commit()
            else
                root.showPosition()
        }
        Keys.onReturnPressed: {
            root.commit()
            root.editingEnded()
        }
        Keys.onEnterPressed: {
            root.commit()
            root.editingEnded()
        }
        Keys.onEscapePressed: root.finishEditing()
        Keys.onUpPressed: root.step(1)
        Keys.onDownPressed: root.step(-1)

        AppText {
            id: unit
            anchors { right: parent.right; rightMargin: Theme.space8 + Theme.lineWidth; verticalCenter: parent.verticalCenter }
            text: "mm"
            color: Theme.text3
            font.pixelSize: Theme.fontCaption
        }
    }
}
