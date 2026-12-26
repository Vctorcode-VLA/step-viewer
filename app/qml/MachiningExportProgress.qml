// 导出时的进度和取消。盖住整个窗口，导出停下之前不能操作别的
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Popup {
    id: root

    required property MachiningZones machining

    popupType: Popup.Item
    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    focus: true
    closePolicy: Popup.NoAutoClose
    visible: machining.exporting
    width: Theme.loadingWidth
    padding: Theme.space16 + Theme.lineWidth
    topPadding: Theme.space14 + Theme.lineWidth
    bottomPadding: Theme.space14 + Theme.lineWidth

    Overlay.modal: Rectangle { color: Theme.scrim }

    background: Rectangle {
        radius: Theme.radiusCard
        color: Theme.surface
        border.width: Theme.lineWidth
        border.color: Theme.border

        DropShadow {}
    }

    contentItem: Item {
        implicitHeight: texts.height

        Column {
            id: texts
            anchors { left: parent.left; right: cancelButton.left; rightMargin: Theme.space16 }
            spacing: Theme.radiusItem

            AppText {
                text: "正在导出"
                font.weight: Font.DemiBold
            }
            AppText {
                width: parent.width
                text: root.machining.exportStatus
                elide: Text.ElideMiddle
                color: Theme.text2
                font.pixelSize: Theme.fontSmall
            }
            ThinProgressBar {
                width: parent.width
                value: root.machining.exportProgress
            }
        }
        ActionButton {
            id: cancelButton
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            text: root.machining.cancelling ? "正在取消…" : "取消"
            enabled: !root.machining.cancelling
            onClicked: root.machining.cancelExport()
        }
    }
}
