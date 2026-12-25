// 模态对话框：标题、内容、底部按钮。Esc 关闭，回车执行默认操作（accepted）。
// 电脑上在窗口里居中；手机上按页面摆，避开状态栏、导航条和挖孔
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Popup {
    id: dialog

    property string title
    property bool closable: false
    property bool hasTextInput: false // 手机上靠上放，给键盘让出位置
    // 手机上整个对话框的高度上限，和除内容以外各部分现在的高度。内容可能很高的对话框用它们限制自己
    readonly property real maximumHeight: (parent?.height ?? 0) - 2 * Theme.popupPageMargin
    readonly property real frameHeight: topPadding + header.height + footerArea.height + bottomPadding
    default property alias bodyData: body.data
    property alias footerData: footer.data
    property alias footerLeftData: footerLeft.data
    signal accepted()

    function accept() {
        if (!visible)
            return
        if (Theme.phone)
            Qt.inputMethod.commit() // 输入法里还没提交的字不在输入框的 text 里
        accepted()
    }

    popupType: Popup.Item
    parent: Theme.phone ? (ApplicationWindow.window?.pageArea ?? null) : Overlay.overlay
    anchors.centerIn: Theme.phone && hasTextInput ? undefined : parent
    x: Theme.phone && hasTextInput && parent ? Math.round((parent.width - width) / 2) : 0
    y: {
        if (!Theme.phone || !hasTextInput || !parent)
            return 0
        const preferred = parent.height < Theme.inputDialogPageHeight ? Theme.popupPageMargin : Theme.inputDialogTop
        return Math.max(Theme.popupPageMargin, Math.min(preferred, parent.height - height - Theme.popupPageMargin))
    }
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    width: Theme.phone && parent ? Math.min(Theme.dialogWidth, parent.width - 2 * Theme.space16) : Theme.dialogWidth
    padding: 0
    topPadding: Theme.dialogTopPadding + Theme.lineWidth
    bottomPadding: Theme.dialogBottomPadding + Theme.lineWidth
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
            id: header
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
            id: footerArea
            width: parent.width
            height: footer.children.length > 0 ? Theme.dialogFooterGap + Theme.controlHeight : 0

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
