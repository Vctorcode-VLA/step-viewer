// “移动到”：选一个文件夹或“未归类”，也可以在里面新建文件夹
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

AppDialog {
    id: dialog

    required property FileLibrary library
    required property FolderNameDialog nameDialog
    property int fileId: 0
    property var fileIds: [] // 一次移动多个文件时用（只用于电脑），空数组表示移动 fileId
    property int targetId: -1 // -1 = 还没选
    property var folders: []
    property var collapsed: ({})

    // 去掉收起的文件夹下面的各级
    readonly property var rows: {
        const result = [{ folderId: 0, name: "未归类", depth: 0, hasChildren: false }]
        let hiddenDepth = -1
        for (let i = 0; i < folders.length; ++i) {
            const folder = folders[i]
            if (hiddenDepth >= 0 && folder.depth > hiddenDepth)
                continue
            hiddenDepth = collapsed[folder.folderId] ? folder.depth : -1
            const hasChildren = i + 1 < folders.length && folders[i + 1].depth > folder.depth
            result.push({ folderId: folder.folderId, name: folder.name, depth: folder.depth, hasChildren: hasChildren })
        }
        return result
    }

    // 手机的页面可能比整个对话框矮，这时列表让出高度，自己上下滑；至少留一行
    readonly property real maximumListHeight: {
        if (!Theme.phone)
            return Theme.pickerMaxHeight
        const available = maximumHeight - frameHeight - Theme.space12 - 2 * listMargin
        return Math.max(Theme.treeItemHeight, Math.min(Theme.pickerMaxHeight, available))
    }
    readonly property int listMargin: Theme.space4 + Theme.lineWidth

    function show(id) {
        fileId = id
        fileIds = []
        targetId = -1
        collapsed = ({})
        folders = library.allFolders()
        title = `移动“${library.fileName(id)}”到`
        open()
    }

    function showMany(ids) {
        show(0)
        fileIds = ids
        title = `移动 ${ids.length} 个文件到`
    }

    function toggle(id) {
        const next = Object.assign({}, collapsed)
        next[id] = !next[id]
        collapsed = next
    }

    onAccepted: {
        if (targetId < 0)
            return
        if (fileIds.length > 0)
            library.moveFiles(fileIds, targetId)
        else
            library.moveFile(fileId, targetId)
        close()
    }

    Connections {
        target: dialog.nameDialog
        enabled: dialog.visible
        function onCreated(folderId) {
            dialog.collapsed = ({})
            dialog.folders = dialog.library.allFolders()
            dialog.targetId = folderId
        }
    }

    Item {
        width: parent.width
        height: Theme.space12 + picker.height

        Rectangle {
            id: picker
            anchors.bottom: parent.bottom
            width: parent.width
            height: Math.min(list.contentHeight, dialog.maximumListHeight) + 2 * dialog.listMargin
            radius: Theme.radiusGroup
            color: "transparent"
            border.width: Theme.lineWidth
            border.color: Theme.border

            ListView {
                id: list
                anchors.fill: parent
                anchors.margins: dialog.listMargin
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                acceptedButtons: Qt.NoButton
                model: dialog.rows
                ScrollBar.vertical: ScrollThumb {}

                delegate: SideItem {
                    required property var modelData

                    width: ListView.view.width
                    name: modelData.name
                    depth: modelData.depth
                    hasChildren: modelData.hasChildren
                    expanded: !dialog.collapsed[modelData.folderId]
                    selected: dialog.targetId === modelData.folderId
                    onClicked: {
                        dialog.targetId = modelData.folderId
                        dialog.contentItem.forceActiveFocus()
                    }
                    onDoubleClicked: dialog.accept()
                    onToggled: dialog.toggle(modelData.folderId)
                }
            }
        }
    }

    footerLeftData: DialogButton {
        kind: "ghost"
        iconName: "folder-plus"
        text: "新建文件夹"
        onClicked: dialog.nameDialog.createIn(Math.max(0, dialog.targetId))
    }
    footerData: [
        DialogButton {
            text: "取消"
            onClicked: dialog.close()
        },
        DialogButton {
            text: "移动"
            kind: "primary"
            enabled: dialog.targetId >= 0
            onClicked: dialog.accept()
        }
    ]
}
