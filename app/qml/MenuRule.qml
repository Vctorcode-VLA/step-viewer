// 菜单里的分隔线
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

MenuSeparator {
    padding: 0
    topPadding: Theme.radiusItem
    bottomPadding: Theme.radiusItem
    leftPadding: Theme.space4
    rightPadding: Theme.space4

    contentItem: Rectangle {
        implicitHeight: Theme.lineWidth
        color: Theme.border
    }
}
