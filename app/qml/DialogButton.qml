// 对话框底部的按钮。手机上有最小宽度，内容居中
import QtQuick
import StepViewer

ActionButton {
    // 内容比最小宽度窄时，多出的部分平分到两边的留白里
    readonly property real spareWidth: Math.max(0, Theme.dialogButtonMinWidth - implicitContentWidth
                                                   - 2 * Theme.buttonPadding)

    implicitHeight: Theme.controlHeight
    leftPadding: Theme.buttonPadding + Math.floor(spareWidth / 2)
    rightPadding: Theme.buttonPadding + spareWidth - Math.floor(spareWidth / 2)
}
