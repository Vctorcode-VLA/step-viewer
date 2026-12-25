// 新建或重命名文件夹。失败时（例如重名）留在对话框里显示原因
import QtQuick
import StepViewer

AppDialog {
    id: dialog

    required property FileLibrary library
    property int folderId: 0 // 0 = 新建
    property int parentFolderId: 0
    property string failure
    signal created(int folderId)

    function createIn(parentId) {
        folderId = 0
        parentFolderId = parentId
        start("")
    }

    function rename(id, name) {
        folderId = id
        start(name)
    }

    function start(name) {
        failure = ""
        input.text = name
        open()
        input.forceActiveFocus()
        input.selectAll()
    }

    hasTextInput: true
    title: folderId === 0 ? "新建文件夹" : "重命名文件夹"

    onAccepted: {
        let newId = 0
        let succeeded
        if (folderId === 0) {
            newId = library.createFolder(parentFolderId, input.text)
            succeeded = newId !== 0
        } else {
            succeeded = library.renameFolder(folderId, input.text)
        }
        if (!succeeded) {
            failure = library.errorText
            library.clearError()
            return
        }
        close()
        if (newId !== 0)
            created(newId)
    }

    Item {
        width: parent.width
        height: Theme.dialogInputGap + input.height

        InputField {
            id: input
            width: parent.width
            height: Theme.controlHeight
            anchors.bottom: parent.bottom
            placeholderText: "文件夹名称"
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
            text: dialog.folderId === 0 ? "新建" : "重命名"
            kind: "primary"
            onClicked: dialog.accept()
        }
    ]
}
