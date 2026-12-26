// 文件库的内容区：子文件夹、网格或列表、空状态
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Flickable {
    id: root

    required property FileLibrary library
    property var selectedIds: []
    property int renamingFileId: 0
    readonly property bool searching: library.searchText.trim().length > 0
    readonly property bool isGrid: AppSettings.viewMode === "grid"
    readonly property int fileCount: isGrid ? gridRepeater.count : listRepeater.count
    signal picked(int fileId, int modifiers, bool forMenu)
    signal opened(int fileId)
    signal fileMenuRequested(int fileId, Item anchor)
    signal folderMenuRequested(int folderId, string name)
    signal fileDragStarted(int fileId, url thumbnailUrl, DragHandler handler)
    signal renameCommitted(int fileId, string baseName)
    signal renameCancelled()
    signal backgroundClicked()
    signal importRequested()

    clip: true
    boundsBehavior: Flickable.StopAtBounds
    acceptedButtons: Qt.NoButton
    contentWidth: width
    contentHeight: column.y + column.height + Theme.space20
    ScrollBar.vertical: ScrollThumb {}

    // 点空白处取消选中。在卡片下层
    MouseArea {
        width: root.width
        height: Math.max(root.height, root.contentHeight)
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: root.backgroundClicked()
    }

    Column {
        id: column
        x: Theme.space20
        y: Theme.space4
        width: root.width - 2 * Theme.space20

        component SectionTitle: Item {
            id: section

            property string title
            property string countText

            width: parent.width
            height: Theme.space16 + Theme.lineSmall + Theme.space10

            Row {
                y: Theme.space16
                spacing: Theme.space6

                AppText {
                    text: section.title
                    color: Theme.text2
                    font.pixelSize: Theme.fontSmall
                    font.weight: Font.DemiBold
                }
                AppText {
                    text: section.countText
                    color: Theme.text3
                    font.pixelSize: Theme.fontSmall
                }
            }
        }

        SectionTitle {
            visible: folderRepeater.count > 0
            title: "文件夹"
        }
        Flow {
            width: parent.width
            spacing: Theme.space12
            visible: folderRepeater.count > 0

            Repeater {
                id: folderRepeater
                model: root.library.subfolders

                delegate: FolderTile {
                    required property int folderId
                    required name
                    required fileCount

                    onClicked: root.library.openFolder(folderId)
                    onContextRequested: root.folderMenuRequested(folderId, name)
                }
            }
        }

        SectionTitle {
            visible: root.searching || root.fileCount > 0
            title: root.searching ? "搜索结果" : "文件"
            countText: root.selectedIds.length > 1 ? `${root.fileCount} · 已选 ${root.selectedIds.length}`
                                                   : root.fileCount
        }

        // 列数随宽度变化，每张卡片不窄于 cardMinWidth
        Flow {
            id: grid

            readonly property int columns: Math.max(1, Math.floor((column.width + Theme.cardGap)
                                                                  / (Theme.cardMinWidth + Theme.cardGap)))
            readonly property real cardWidth: Math.floor((column.width - (columns - 1) * Theme.cardGap) / columns)

            width: parent.width
            spacing: Theme.cardGap
            visible: root.isGrid && root.fileCount > 0

            Repeater {
                id: gridRepeater
                model: root.isGrid ? root.library.files : null

                delegate: FileCard {
                    width: grid.cardWidth
                    selectedIds: root.selectedIds
                    renamingFileId: root.renamingFileId
                    searching: root.searching
                    onPicked: (fileId, modifiers, forMenu) => root.picked(fileId, modifiers, forMenu)
                    onOpened: fileId => root.opened(fileId)
                    onMenuRequested: (fileId, anchor) => root.fileMenuRequested(fileId, anchor)
                    onDragStarted: (fileId, thumbnailUrl, handler) => root.fileDragStarted(fileId, thumbnailUrl, handler)
                    onRenameCommitted: (fileId, baseName) => root.renameCommitted(fileId, baseName)
                    onRenameCancelled: root.renameCancelled()
                }
            }
        }

        Rectangle {
            width: parent.width
            height: listColumn.height + 2 * Theme.lineWidth
            visible: !root.isGrid && root.fileCount > 0
            radius: Theme.radiusCard
            color: "transparent"
            border.width: Theme.lineWidth
            border.color: Theme.border

            Column {
                id: listColumn
                x: Theme.lineWidth
                y: Theme.lineWidth
                width: parent.width - 2 * Theme.lineWidth

                Rectangle {
                    id: head

                    function title(key, label) {
                        if (AppSettings.sortKey !== key)
                            return label
                        return `${label} ${AppSettings.sortDescending ? "↓" : "↑"}`
                    }

                    width: parent.width
                    height: Theme.rowHeadHeight
                    topLeftRadius: Theme.radiusMenu
                    topRightRadius: Theme.radiusMenu
                    color: Theme.surface2

                    component HeadText: AppText {
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.text2
                        font.pixelSize: Theme.fontSmall
                    }

                    HeadText {
                        x: Theme.space10 + Theme.rowThumbColumn
                        text: head.title("name", "名称")
                    }
                    HeadText {
                        x: parent.width - Theme.space8 - Theme.rowMoreColumn - Theme.rowDateColumn - Theme.rowSizeColumn
                        text: head.title("size", "大小")
                    }
                    HeadText {
                        x: parent.width - Theme.space8 - Theme.rowMoreColumn - Theme.rowDateColumn
                        text: head.title("time", "导入时间")
                    }
                }

                Repeater {
                    id: listRepeater
                    model: root.isGrid ? null : root.library.files

                    delegate: FileListRow {
                        required property int index

                        width: listColumn.width
                        last: index === listRepeater.count - 1
                        selectedIds: root.selectedIds
                        renamingFileId: root.renamingFileId
                        searching: root.searching
                        onPicked: (fileId, modifiers, forMenu) => root.picked(fileId, modifiers, forMenu)
                        onOpened: fileId => root.opened(fileId)
                        onMenuRequested: (fileId, anchor) => root.fileMenuRequested(fileId, anchor)
                        onDragStarted: (fileId, thumbnailUrl, handler) => root.fileDragStarted(fileId, thumbnailUrl, handler)
                        onRenameCommitted: (fileId, baseName) => root.renameCommitted(fileId, baseName)
                        onRenameCancelled: root.renameCancelled()
                    }
                }
            }
        }

        Item {
            width: parent.width
            height: Theme.space16 + emptyState.height
            visible: emptyState.needed

            EmptyState {
                id: emptyState

                readonly property bool libraryEmpty: root.library.currentFolderId === 0
                                                     && root.library.totalFileCount === 0
                readonly property bool needed: root.fileCount === 0
                                               && (root.searching || folderRepeater.count === 0 || libraryEmpty)

                anchors.bottom: parent.bottom
                width: parent.width
                iconName: root.searching ? "search" : libraryEmpty ? "cube" : "folder"
                title: root.searching ? "没有找到匹配的文件"
                                      : libraryEmpty ? "文件库还是空的" : "这个文件夹是空的"
                description: root.searching ? "搜索按文件名在整个文件库里查找，换个词试试"
                             : libraryEmpty ? "点“导入”，或把 STEP 文件拖进窗口"
                                            : "点“导入”，或把 STEP 文件拖进窗口，就会放进这个文件夹"
                canImport: !root.searching
                onImportRequested: root.importRequested()
            }
        }
    }
}
