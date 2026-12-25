// 手机上给文件改名，扩展名保持不变。失败时（例如重名）留在对话框里显示原因
import QtQuick
import StepViewer

AppDialog {
    id: dialog

    required property FileLibrary library
    property int fileId: 0
    property string oldBaseName
    property string failure

    function rename(id) {
        fileId = id
        const name = library.fileName(id)
        const dot = name.lastIndexOf(".")
        oldBaseName = dot < 0 ? name : name.slice(0, dot)
        failure = ""
        input.text = oldBaseName
        open()
        input.forceActiveFocus()
        input.selectAll()
    }

    hasTextInput: true
    title: "重命名"

    onAccepted: {
        if (input.text.trim() !== oldBaseName && !library.renameFile(fileId, input.text)) {
            failure = library.errorText
            library.clearError()
            return
        }
        close()
    }

    Item {
        width: parent.width
        height: Theme.dialogInputGap + input.height

        InputField {
            id: input
            width: parent.width
            height: Theme.controlHeight
            anchors.bottom: parent.bottom
            placeholderText: "文件名"
            onTextEdited: dialog.failure = ""
        }
    }
    AppText {
        width: parent.width
        topPadding: Theme.space8
        visible: text.length > 0
        text: dialog.failure
        color: Theme.danger
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
    }

    footerData: [
        DialogButton {
            text: "取消"
            onClicked: dialog.close()
        },
        DialogButton {
            text: "确定"
            kind: "primary"
            onClicked: dialog.accept()
        }
    ]
}
