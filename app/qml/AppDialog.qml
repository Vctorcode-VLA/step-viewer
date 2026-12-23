// 模态对话框：标题、内容、底部按钮。Esc 关闭，回车执行默认操作（accepted）
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Popup {
    id: dialog

    property string title
    property bool closable: false
    default property alias bodyData: body.data
    property alias footerData: footer.data
    property alias footerLeftData: footerLeft.data
    signal accepted()

    function accept() {
        if (visible)
            accepted()
    }

    popupType: Popup.Item
    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    width: Theme.dialogWidth
    padding: 0
    topPadding: Theme.space18 + Theme.lineWidth
    bottomPadding: Theme.space16 + Theme.lineWidth
    leftPadding: Theme.space20 + Theme.lineWidth
    rightPadding: Theme.space20 + Theme.lineWidth

    Overlay.modal: Rectangle { color: Theme.scrim }

    background: Rectangle {
        radius: Theme.radiusCard
        color: Theme.surface
        border.width: Theme.lineWidth
        border.color: Theme.border

        DropShadow {}
        // 点在对话框空白处时把焦点从输入框收回来
        MouseArea {
            anchors.fill: parent
            onClicked: column.forceActiveFocus()
        }
    }

    contentItem: Column {
        id: column
        focus: true
        Keys.onReturnPressed: dialog.accept()
        Keys.onEnterPressed: dialog.accept()

        Item {
            width: parent.width
            height: titleText.implicitHeight

            AppText {
                id: titleText
                width: parent.width - (dialog.closable ? Theme.controlHeight : 0)
                text: dialog.title
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontTitle
                font.weight: Font.DemiBold
            }
            IconButton {
                anchors { right: parent.right; rightMargin: -Theme.space8; verticalCenter: parent.verticalCenter }
                visible: dialog.closable
                iconName: "close"
                onClicked: dialog.close()
            }
        }

        Column {
            id: body
            width: parent.width
        }

        Item {
            width: parent.width
            height: footer.children.length > 0 ? Theme.space18 + Theme.controlHeight : 0

            Row {
                id: footerLeft
                anchors { left: parent.left; leftMargin: -Theme.space8; bottom: parent.bottom }
            }
            Row {
                id: footer
                anchors { right: parent.right; bottom: parent.bottom }
                spacing: Theme.space8
            }
        }
    }
}
