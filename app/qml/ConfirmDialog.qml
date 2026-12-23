// 确认框：ask() 给出标题、说明、确认按钮的文字和确认后要做的事
import QtQuick
import StepViewer

AppDialog {
    id: dialog

    property string message
    property string confirmText
    property bool destructive: false
    property var action: null

    function ask(newTitle, newMessage, newConfirmText, isDestructive, newAction) {
        title = newTitle
        message = newMessage
        confirmText = newConfirmText
        destructive = isDestructive
        action = newAction
        open()
    }

    onAccepted: {
        const run = action
        action = null
        close()
        if (run)
            run()
    }

    AppText {
        width: parent.width
        topPadding: Theme.space8
        text: dialog.message
        color: Theme.text2
        wrapMode: Text.Wrap
    }

    footerData: [
        ActionButton {
            text: "取消"
            onClicked: dialog.close()
        },
        ActionButton {
            text: dialog.confirmText
            kind: dialog.destructive ? "danger" : "primary"
            onClicked: dialog.accept()
        }
    ]
}
