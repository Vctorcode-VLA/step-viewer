// 控件的名称提示，写在控件里面。电脑上光标停住一会儿后显示；手机上长按时显示，松开后再留一会儿
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

ToolTip {
    id: root

    required property Item target // 提示的是哪个控件，就是它的上一级
    property bool hovered: false // 光标在控件上，只有电脑用
    property bool pressed: false // 控件正按着
    property bool held: false

    // 手机上由控件的 pressAndHold 调用。电脑上不能连接那个信号：连接后按得久一点再松开就不算单击
    function showHeld() {
        held = true
    }

    readonly property Timer lingerTimer: Timer {
        interval: Theme.tooltipLinger
        onTriggered: root.held = false
    }

    onPressedChanged: {
        if (pressed) {
            lingerTimer.stop()
            held = false
        } else if (held) {
            lingerTimer.start()
        }
    }

    popupType: Popup.Item
    visible: text.length > 0 && (Theme.phone ? held : hovered)
    delay: Theme.phone ? 0 : Theme.tooltipDelay
    x: (target.width - width) / 2
    y: target.height + Theme.space6
    margins: Theme.space4
    // 手机上提示要留在页面里，窗口里状态栏、导航条占的地方也要让开；undefined 时由 margins 决定
    topMargin: Theme.phone ? Theme.popupPageMargin + (Overlay.overlay?.SafeArea.margins.top ?? 0) : undefined
    bottomMargin: Theme.phone ? Theme.popupPageMargin + (Overlay.overlay?.SafeArea.margins.bottom ?? 0) : undefined
    leftMargin: Theme.phone ? Theme.popupPageMargin + (Overlay.overlay?.SafeArea.margins.left ?? 0) : undefined
    rightMargin: Theme.phone ? Theme.popupPageMargin + (Overlay.overlay?.SafeArea.margins.right ?? 0) : undefined
    padding: Theme.space6

    contentItem: AppText {
        text: root.text
        font.pixelSize: Theme.fontSmall
    }
    background: Rectangle {
        radius: Theme.radiusControl
        color: Theme.surface
        border.width: Theme.lineWidth
        border.color: Theme.border
    }
}
