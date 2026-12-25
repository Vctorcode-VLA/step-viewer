// 按钮：normal（带边框）、primary、danger、ghost（无边框）
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Button {
    id: control

    property string kind: "normal"
    property string iconName
    property string trailingIconName
    readonly property bool isFilled: kind === "primary" || kind === "danger"
    readonly property color contentColor: !enabled ? Theme.text3
                                          : isFilled ? Theme.accentText
                                          : kind === "ghost" ? ghostColor : Theme.text
    readonly property bool hoverShown: hovered && Theme.hoverEffects
    property color ghostColor: Theme.text2
    property int fontSize: Theme.fontBody
    property int fontWeight: isFilled ? Font.DemiBold : Font.Normal // ghost 按钮禁用时一律用常规字重

    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: Theme.buttonHeight
    padding: 0
    leftPadding: Theme.buttonPadding
    rightPadding: Theme.buttonPadding
    focusPolicy: Qt.TabFocus
    // 焦点在按钮上时回车按的是它，不是对话框的默认按钮
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    contentItem: Row {
        spacing: Theme.buttonIconGap

        AppIcon {
            anchors.verticalCenter: parent.verticalCenter
            visible: control.iconName.length > 0
            name: control.iconName
            color: control.contentColor
        }
        AppText {
            anchors.verticalCenter: parent.verticalCenter
            text: control.text
            color: control.contentColor
            font.pixelSize: control.fontSize
            font.weight: !control.enabled && control.kind === "ghost" ? Font.Normal : control.fontWeight
        }
        AppIcon {
            anchors.verticalCenter: parent.verticalCenter
            visible: control.trailingIconName.length > 0
            name: control.trailingIconName
            size: Theme.iconSmall
            color: control.contentColor
        }
    }

    background: Rectangle {
        radius: Theme.radiusControl
        color: {
            if (!control.enabled)
                return control.kind === "ghost" ? "transparent" : Theme.surface2
            if (control.isFilled) {
                const base = control.kind === "danger" ? Theme.danger : Theme.accent
                return control.down ? Qt.darker(base, 1.15) : control.hoverShown ? Qt.darker(base, 1.07) : base
            }
            if (control.down)
                return Theme.surface3
            if (control.hoverShown)
                return Theme.surface2
            return control.kind === "ghost" ? "transparent" : Theme.surface
        }
        border.width: control.visualFocus ? 2 * Theme.lineWidth : Theme.lineWidth
        border.color: control.visualFocus ? (control.isFilled ? Theme.text : Theme.accent)
                      : !control.enabled ? (control.kind === "ghost" ? "transparent" : Theme.border)
                      : control.kind === "normal" ? Theme.borderStrong : "transparent"
    }
}
