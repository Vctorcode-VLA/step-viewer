// 文件库页：侧栏、工具栏、内容区，以及它们的菜单、对话框和快捷键
import QtQuick
import QtQuick.Dialogs
import StepViewer

Item {
    id: page

    required property FileLibrary library
    required property MachiningZones machining
    required property MachiningDialogs machiningDialogs
    property int renamingFileId: 0
    readonly property bool dialogOpen: folderNameDialog.visible || moveDialog.visible || confirmDialog.visible
                                       || settingsDialog.visible || machiningDialogs.dialogOpen
                                       || machiningPanel.dialogOpen
    readonly property bool popupOpen: dialogOpen || fileMenu.visible || folderMenu.visible || toolbar.menuOpen
    // 对选中文件的键盘操作是否有效
    readonly property bool canActOnSelection: visible && selection.count > 0 && renamingFileId === 0
                                              && !toolbar.searchEditing && !popupOpen && !machiningPanel.editing
    signal openRequested(int fileId)

    FileSelection { id: selection }

    function clearSelection() {
        selection.clear()
        renamingFileId = 0
    }

    function startRename(fileId) {
        selection.selectOnly(fileId)
        renamingFileId = fileId
    }

    function commitRename(fileId, baseName) {
        if (renamingFileId !== fileId)
            return
        renamingFileId = 0
        const oldName = library.fileName(fileId)
        const dot = oldName.lastIndexOf(".")
        if (baseName.trim() !== (dot < 0 ? oldName : oldName.slice(0, dot)))
            library.renameFile(fileId, baseName)
        forceActiveFocus()
    }

    // 单击和右键（含“更多”按钮）怎么改选中
    function pickFile(fileId, modifiers, forMenu) {
        if (!forMenu)
            selection.click(fileId, modifiers, library.listedFileIds())
        else if (!selection.contains(fileId)) // 右键点在已选中的文件上时保持多选
            selection.selectOnly(fileId)
        forceActiveFocus()
    }

    // 从卡片或列表行拖出：拖的是全部选中的文件，被拖的没选中时先只选中它
    function startFileDrag(fileId, thumbnailUrl, handler) {
        pickFile(fileId, Qt.NoModifier, true)
        dragGhost.start(handler, selection.ids, library.fileName(fileId), thumbnailUrl)
    }

    function addToZone(zoneId, fileIds) {
        machining.addFiles(zoneId, fileIds)
        AppSettings.machiningPanelVisible = true // 一栏收起时看不到结果
    }

    // 删除选中的文件，先问一下
    function askDeleteSelection() {
        const ids = selection.ids
        const single = ids.length === 1
        const title = single ? `删除“${library.fileName(ids[0])}”？` : `删除选中的 ${ids.length} 个文件？`
        const message = single ? "文件库里的这份文件和它的缓存会一并删除，不能恢复。导入时的原文件不受影响。"
                               : "文件库里的这些文件和它们的缓存会一并删除，不能恢复。导入时的原文件不受影响。"
        const zoneCount = single ? machining.zoneCountOfFile(ids[0]) : 0
        const zoneNote = zoneCount > 0 ? `\n它在 ${zoneCount} 个加工区里的登记也会一并去掉。`
                         : !single && ids.some(id => machining.zoneCountOfFile(id) > 0)
                           ? "\n它们在加工区里的登记也会一并去掉。" : ""
        confirmDialog.ask(title, message + zoneNote, "删除", true, () => {
            if (single)
                library.deleteFile(ids[0])
            else
                library.deleteFiles(ids)
            selection.clear()
        })
    }

    function askDeleteFolder(folderId, name) {
        const folders = library.allFolders()
        const start = folders.findIndex(folder => folder.folderId === folderId)
        if (start < 0)
            return
        let files = folders[start].fileCount
        let end = start + 1
        while (end < folders.length && folders[end].depth > folders[start].depth)
            files += folders[end++].fileCount
        const subfolders = end > start + 1 ? "它的子文件夹会一并删除。" : ""
        const contents = files > 0 ? `其中的 ${files} 个文件不会被删除，可在“全部文件”里找到。` : "其中没有文件。"
        confirmDialog.ask(`删除文件夹“${name}”？`, subfolders + contents, "删除", true,
                          () => library.deleteFolder(folderId))
    }

    function showFolderMenu(folderId, name) {
        folderMenu.folderId = folderId
        folderMenu.folderName = name
        folderMenu.popup()
    }

    function showFileMenu(fileId, anchor) {
        fileMenu.fileId = fileId
        if (anchor)
            fileMenu.popup(anchor, anchor.width - fileMenu.width, anchor.height + Theme.space4)
        else
            fileMenu.popup()
    }

    Connections {
        target: page.library
        function onCurrentFolderChanged() {
            page.clearSelection()
            content.contentY = 0
        }
        function onSearchTextChanged() {
            page.clearSelection()
            content.contentY = 0
        }
    }

    SideBar {
        id: sideBar
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: Theme.sideWidth
        library: page.library
        onNewFolderRequested: folderNameDialog.createIn(page.library.currentFolderId)
        onFolderMenuRequested: (folderId, name) => page.showFolderMenu(folderId, name)
        onSettingsRequested: settingsDialog.show()
    }

    // 右边和下边的边框画到窗口外面
    Rectangle {
        anchors {
            left: sideBar.right
            top: parent.top
            right: parent.right
            rightMargin: -Theme.lineWidth
            bottom: parent.bottom
            bottomMargin: -Theme.lineWidth
        }
        topLeftRadius: Theme.radiusCard
        color: Theme.surface
        border.width: Theme.lineWidth
        border.color: Theme.border
    }

    Item {
        id: main
        anchors {
            left: sideBar.right
            leftMargin: Theme.lineWidth
            top: parent.top
            topMargin: Theme.lineWidth
            // 看设置而不是这一栏的 visible：页面隐藏时它也是 false，主区变宽重排会丢掉滚动位置
            right: AppSettings.machiningPanelVisible ? machiningPanel.left : parent.right
            bottom: parent.bottom
        }

        LibraryToolbar {
            id: toolbar
            anchors { left: parent.left; right: parent.right; top: parent.top }
            library: page.library
            onImportRequested: importDialog.open()
        }

        LibraryContent {
            id: content
            anchors { left: parent.left; right: parent.right; top: toolbar.bottom; bottom: parent.bottom }
            library: page.library
            selectedIds: selection.ids
            renamingFileId: page.renamingFileId
            onPicked: (fileId, modifiers, forMenu) => page.pickFile(fileId, modifiers, forMenu)
            onOpened: fileId => page.openRequested(fileId)
            onFileMenuRequested: (fileId, anchor) => page.showFileMenu(fileId, anchor)
            onFolderMenuRequested: (folderId, name) => page.showFolderMenu(folderId, name)
            onFileDragStarted: (fileId, thumbnailUrl, handler) => page.startFileDrag(fileId, thumbnailUrl, handler)
            onRenameCommitted: (fileId, baseName) => page.commitRename(fileId, baseName)
            onRenameCancelled: {
                page.renamingFileId = 0
                page.forceActiveFocus()
            }
            onBackgroundClicked: {
                page.forceActiveFocus() // 正在改名时由此确认
                selection.clear()
            }
            onImportRequested: importDialog.open()
            onIsGridChanged: page.renamingFileId = 0
        }

        Column {
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: Theme.space16 }
            width: Math.min(parent.width - 2 * Theme.space16, Theme.bannerMaxWidth)
            spacing: Theme.space8

            MessageBanner {
                width: parent.width
                isError: false
                message: page.library.noticeText
                onDismissed: page.library.clearNotice()
                onMessageChanged: noticeTimer.restart()
            }
            MessageBanner {
                width: parent.width
                message: page.library.errorText
                onDismissed: page.library.clearError()
            }
        }

        Timer {
            id: noticeTimer
            interval: Theme.noticeDuration
            onTriggered: page.library.clearNotice()
        }

        DropHint {
            anchors { left: parent.left; right: parent.right; top: toolbar.bottom; bottom: parent.bottom }
            anchors.margins: Theme.space16
            visible: dropArea.containsDrag
            targetName: page.library.currentFolderId === 0
                        ? "文件库" : `“${page.library.currentPath[page.library.currentPath.length - 1]?.name ?? ""}”`
        }
    }

    MachiningPanel {
        id: machiningPanel
        anchors { right: parent.right; top: parent.top; topMargin: Theme.lineWidth; bottom: parent.bottom }
        visible: AppSettings.machiningPanelVisible
        machining: page.machining
        dialogs: page.machiningDialogs
    }

    // 从外面拖进文件来导入。不盖住加工区一栏：盖住的话，往加工区里拖文件时它的放置区会不停地进出
    DropArea {
        id: dropArea
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom; right: main.right }
        enabled: !page.dialogOpen
        onEntered: drag => drag.accepted = drag.hasUrls
        onDropped: drop => {
            if (drop.hasUrls) {
                page.library.importFiles(drop.urls)
                drop.accept(Qt.CopyAction) // 不能让来源把原文件当作移走了
            }
        }
    }

    // 声明在加工区一栏后面，画在它上面
    FileDragGhost { id: dragGhost }

    FileDialog {
        id: importDialog
        title: "导入 STEP 文件"
        fileMode: FileDialog.OpenFiles
        // STEP 没有标准的 MIME 类型，安卓上按扩展名过滤会让文件选不中，改为选完后检查
        nameFilters: Qt.platform.os === "android" ? [] : ["STEP 文件 (*.step *.stp)"]
        onAccepted: page.library.importFiles(selectedFiles)
    }

    // 菜单关闭时会把焦点还给原来的控件，改名和打开对话框要等它关完
    PopupMenu {
        id: fileMenu

        property int fileId: 0
        readonly property bool single: selection.count === 1

        delegate: SubmenuEntry { iconName: "box" }

        // 菜单顶上不可点的小字
        component MenuHeading: AppText {
            leftPadding: Theme.menuEntryPadding
            topPadding: Theme.space6
            bottomPadding: Theme.space4
            color: Theme.text3
            font.pixelSize: Theme.fontSmall
        }

        // 不显示的条目高度要设成 0，否则菜单里留下空行
        MenuHeading {
            text: `已选 ${selection.count} 个文件`
            visible: !fileMenu.single
            height: fileMenu.single ? 0 : implicitHeight
        }
        MenuEntry {
            visible: fileMenu.single
            enabled: fileMenu.single // 隐藏的条目还能被方向键选到
            height: fileMenu.single ? implicitHeight : 0
            text: "打开"
            iconName: "cube"
            keyHint: "Enter"
            onTriggered: page.openRequested(fileMenu.fileId)
        }
        MenuEntry {
            visible: fileMenu.single
            enabled: fileMenu.single // 隐藏的条目还能被方向键选到
            height: fileMenu.single ? implicitHeight : 0
            text: "重命名"
            iconName: "pencil"
            keyHint: "F2"
            onTriggered: Qt.callLater(page.startRename, fileMenu.fileId)
        }
        // “加入加工区”这一项由 delegate 生成，文字取自子菜单的 title
        PopupMenu {
            id: zoneMenu

            readonly property bool hasZones: page.machining.zones.length > 0

            title: "加入加工区"

            // 用 Repeater 的话，加工区更新后重建的条目会排到“新建加工区…”后面
            Instantiator {
                model: page.machining.zones
                onObjectAdded: (index, object) => zoneMenu.insertItem(index, object)
                onObjectRemoved: (index, object) => zoneMenu.removeItem(object)

                delegate: MenuEntry {
                    required property var modelData

                    text: zoneName.elidedText
                    iconName: "box"
                    // 放入后 zones 会更新，这些条目随之重建，要等这次点击处理完
                    onTriggered: Qt.callLater(page.addToZone, modelData.zoneId, selection.ids)

                    TextMetrics {
                        id: zoneName
                        text: modelData.name
                        font.pixelSize: Theme.fontBody
                        elide: Text.ElideRight
                        elideWidth: Theme.menuWidth - 2 * Theme.menuPadding - 2 * Theme.menuEntryPadding
                                    - Theme.menuIconSize - Theme.menuEntryGap
                    }
                }
            }
            MenuRule {
                visible: zoneMenu.hasZones
                height: zoneMenu.hasZones ? implicitHeight : 0
            }
            MenuEntry {
                text: "新建加工区…"
                iconName: "plus"
                onTriggered: Qt.callLater(page.machiningDialogs.newZone, selection.ids)
            }
        }
        MenuEntry {
            text: "导出 STEP…"
            iconName: "export"
            onTriggered: Qt.callLater(page.machiningDialogs.exportFiles, selection.ids)
        }
        MenuEntry {
            text: "移动到…"
            iconName: "move"
            onTriggered: {
                if (fileMenu.single)
                    Qt.callLater(moveDialog.show, fileMenu.fileId)
                else
                    Qt.callLater(moveDialog.showMany, selection.ids)
            }
        }
        MenuRule {}
        MenuEntry {
            text: "删除"
            iconName: "trash"
            keyHint: "Del"
            danger: true
            onTriggered: Qt.callLater(page.askDeleteSelection)
        }
    }

    PopupMenu {
        id: folderMenu

        property int folderId: 0
        property string folderName

        MenuEntry {
            text: "重命名"
            iconName: "pencil"
            onTriggered: Qt.callLater(folderNameDialog.rename, folderMenu.folderId, folderMenu.folderName)
        }
        MenuEntry {
            text: "删除"
            iconName: "trash"
            danger: true
            onTriggered: Qt.callLater(page.askDeleteFolder, folderMenu.folderId, folderMenu.folderName)
        }
    }

    ConfirmDialog { id: confirmDialog }
    MoveDialog {
        id: moveDialog
        library: page.library
        nameDialog: folderNameDialog
    }
    // 要能叠在“移动到”上面，声明在它后面
    FolderNameDialog {
        id: folderNameDialog
        library: page.library
    }
    SettingsDialog {
        id: settingsDialog
        library: page.library
    }

    // 改名或移动后文件可能不再属于当前的文件夹或搜索结果，留着选中会让快捷键作用到看不见的文件
    Connections {
        target: page.library.files
        function onRowsRemoved() {
            selection.keepOnly(page.library.listedFileIds())
            if (page.renamingFileId !== 0 && !page.library.isListed(page.renamingFileId))
                page.renamingFileId = 0
        }
    }

    Shortcut {
        sequences: [StandardKey.Find]
        enabled: page.visible && !page.popupOpen
        onActivated: toolbar.focusSearch()
    }
    Shortcut {
        sequence: "F2"
        enabled: page.canActOnSelection && selection.count === 1
        onActivated: page.startRename(selection.singleId)
    }
    Shortcut {
        sequence: "Del"
        enabled: page.canActOnSelection
        onActivated: page.askDeleteSelection()
    }
    Shortcut {
        sequences: ["Return", "Enter"]
        enabled: page.canActOnSelection && selection.count === 1
        onActivated: page.openRequested(selection.singleId)
    }
}
