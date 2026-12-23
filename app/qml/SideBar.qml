// 文件库的侧栏：全部文件、文件夹树、数据占用和设置入口
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Item {
    id: root

    required property FileLibrary library
    signal newFolderRequested()
    signal folderMenuRequested(int folderId, string name)
    signal settingsRequested()

    SideItem {
        id: allFiles
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.space10; topMargin: Theme.space6 }
        iconName: "storage"
        name: "全部文件"
        hasTwisty: false
        countText: root.library.totalFileCount
        selected: root.library.currentFolderId === 0
        onClicked: root.library.openFolder(0)
    }

    Item {
        id: folderLabel
        anchors { left: allFiles.left; right: allFiles.right; top: allFiles.bottom; topMargin: Theme.space14 }
        height: Theme.smallIconButton

        AppText {
            anchors { left: parent.left; leftMargin: Theme.space8; verticalCenter: parent.verticalCenter }
            text: "文件夹"
            color: Theme.text3
            font.pixelSize: Theme.fontSmall
        }
        IconButton {
            anchors.right: parent.right
            size: Theme.smallIconButton
            iconName: "folder-plus"
            onClicked: root.newFolderRequested()
        }
    }

    ListView {
        anchors {
            left: allFiles.left
            right: allFiles.right
            top: folderLabel.bottom
            topMargin: Theme.space2
            bottom: foot.top
            bottomMargin: Theme.space8
        }
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        acceptedButtons: Qt.NoButton
        model: root.library.folderTree
        ScrollBar.vertical: ScrollThumb {}

        delegate: SideItem {
            required property int folderId
            required property int fileCount
            required name
            required depth
            required hasChildren
            required expanded

            width: ListView.view.width
            countText: fileCount
            selected: root.library.currentFolderId === folderId
            onClicked: root.library.openFolder(folderId)
            onToggled: root.library.toggleExpanded(folderId)
            onContextRequested: root.folderMenuRequested(folderId, name)
        }
    }

    Column {
        id: foot
        anchors { left: allFiles.left; right: allFiles.right; bottom: parent.bottom; bottomMargin: Theme.space10 }
        spacing: Theme.space8

        Rectangle {
            width: parent.width
            height: Theme.lineWidth
            color: Theme.border
        }

        Column {
            x: Theme.space8
            width: parent.width - 2 * Theme.space8
            topPadding: Theme.space2
            spacing: Theme.space6

            Item {
                width: parent.width
                height: Theme.lineSmall

                AppText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "数据占用"
                    color: Theme.text2
                    font.pixelSize: Theme.fontSmall
                }
                AppText {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    text: root.library.formatSize(root.library.filesBytes + root.library.cacheBytes)
                    font.pixelSize: Theme.fontSmall
                    font.weight: Font.DemiBold
                }
            }

            UsageBar {
                width: parent.width
                filesBytes: root.library.filesBytes
                cacheBytes: root.library.cacheBytes
            }

            Row {
                spacing: Theme.space12

                Repeater {
                    model: [
                        { label: "文件", bytes: root.library.filesBytes, color: Theme.accent },
                        { label: "缓存", bytes: root.library.cacheBytes, color: Theme.text3 }
                    ]

                    delegate: Row {
                        id: legend

                        required property var modelData

                        spacing: Theme.radiusItem

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: Theme.legendDot
                            height: width
                            radius: width / 2
                            color: legend.modelData.color
                        }
                        AppText {
                            text: `${legend.modelData.label} ${root.library.formatSize(legend.modelData.bytes)}`
                            color: Theme.text3
                            font.pixelSize: Theme.fontTiny
                        }
                    }
                }
            }
        }

        SideItem {
            width: parent.width
            iconName: "settings"
            name: "设置"
            hasTwisty: false
            onClicked: root.settingsRequested()
        }
    }
}
