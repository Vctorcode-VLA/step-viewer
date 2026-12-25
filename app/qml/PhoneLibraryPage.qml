// 手机的文件库页：顶栏、搜索、子文件夹、网格或列表、空状态，以及它们的菜单、弹窗和设置页。
// 横屏时搜索框和网格 / 列表切换并进顶栏
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Shapes
import StepViewer

Item {
    id: page

    required property FileLibrary library
    required property ParseStats parseStats
    signal openRequested(int fileId)

    property bool settingsOpen: false
    readonly property bool landscape: width > height
    readonly property bool searching: library.searchText.trim().length > 0
    readonly property bool isGrid: AppSettings.viewMode === "grid"
    readonly property int fileCount: isGrid ? gridRepeater.count : listRepeater.count
    // 上一级文件夹；在根目录或它下面一层时是“全部文件”
    readonly property var parentFolder: library.currentPath[library.currentPath.length - 2]
                                        ?? ({ folderId: 0, name: "全部文件" })

    // 叠在上面的排在前面
    readonly property var popups: [fileMenu, folderMenu, sortMenu, folderNameDialog, fileNameDialog, confirmDialog,
                                   moveDialog]

    // 要离开这一页时用：菜单和弹窗不能留在查看页上面
    function closePopups() {
        popups.forEach(popup => popup.close())
        search.releaseFocus()
    }

    // 返回键：关掉一层界面时返回 true；已经在最外层时返回 false，由窗口退出程序
    function handleBack() {
        const open = popups.find(popup => popup.visible)
        if (open)
            open.close()
        else if (settingsOpen)
            settingsOpen = false
        else if (library.searchText.length > 0) {
            library.searchText = ""
            search.releaseFocus()
        } else if (library.currentFolderId !== 0)
            library.openFolder(parentFolder.folderId)
        else
            return false
        return true
    }

    function closeMenus() {
        fileMenu.close()
        folderMenu.close()
        sortMenu.close()
    }

    function openFile(fileId) {
        search.releaseFocus()
        page.openRequested(fileId)
    }

    // 菜单贴着 ⋯ 画出来的部分下面、右对齐，放不下时 Qt 把它挪回页面里
    function showFileMenu(fileId, anchor) {
        search.releaseFocus()
        fileMenu.fileId = fileId
        fileMenu.popup(anchor, anchor.width - anchor.backgroundInset - fileMenu.width,
                       anchor.height - anchor.backgroundInset)
    }

    function showFolderMenu(folderId, name, anchor) {
        search.releaseFocus()
        folderMenu.folderId = folderId
        folderMenu.folderName = name
        folderMenu.popup(anchor, 0, anchor.height + Theme.space4)
    }

    function askDeleteFile(fileId) {
        confirmDialog.ask(`删除“${library.fileName(fileId)}”？`,
                          "文件库里的这份文件和它的缓存会一并删除，不能恢复。导入时的原文件不受影响。",
                          "删除", true, () => library.deleteFile(fileId))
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

    onLandscapeChanged: closeMenus()
    onSettingsOpenChanged: {
        if (settingsOpen) {
            search.releaseFocus()
            library.refreshUsage()
        }
    }

    Connections {
        target: page.library
        function onCurrentFolderChanged() {
            content.contentY = 0
            folderStrip.contentX = 0
        }
        function onSearchTextChanged() {
            content.contentY = 0
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.surface
    }

    Item {
        anchors.fill: parent
        visible: !page.settingsOpen

        PhoneTopBar {
            id: topBar
            anchors { left: parent.left; right: parent.right; top: parent.top }
            height: page.landscape ? Theme.topBarLandscapeHeight : Theme.topBarHeight
            backShown: page.library.currentFolderId !== 0
            title: page.library.currentFolderId === 0
                   ? "全部文件" : page.library.currentPath[page.library.currentPath.length - 1]?.name ?? ""
            subtitle: page.library.currentFolderId === 0 ? "" : page.parentFolder.name
            largeTitle: page.library.currentFolderId === 0
            onBackRequested: page.library.openFolder(page.parentFolder.folderId)

            Item {
                id: barSearchSlot
                visible: page.landscape
                width: Theme.searchWidth
                height: parent.height
            }
            Item {
                id: barSwitchSlot
                visible: page.landscape
                width: Theme.space10 + viewSwitch.implicitWidth + Theme.space2
                height: parent.height
            }
            IconButton {
                anchors.verticalCenter: parent.verticalCenter
                iconName: "settings"
                tip: "设置"
                onClicked: page.settingsOpen = true
            }
            Item {
                width: Theme.space4 + importButton.width + Theme.space8
                height: parent.height

                ActionButton {
                    id: importButton
                    x: Theme.space4
                    anchors.verticalCenter: parent.verticalCenter
                    kind: "primary"
                    iconName: "import"
                    text: "导入"
                    onClicked: importDialog.open()
                }
            }
        }

        Item {
            id: toolsRow
            anchors { left: parent.left; right: parent.right; top: topBar.bottom }
            height: page.landscape ? 0 : Theme.space8 + Theme.controlHeight + Theme.space2
            visible: !page.landscape

            Item {
                id: rowSearchSlot
                x: Theme.space16
                y: Theme.space8
                width: parent.width - 2 * Theme.space16 - Theme.space10 - viewSwitch.implicitWidth
                height: Theme.controlHeight
            }
            Item {
                id: rowSwitchSlot
                x: rowSearchSlot.x + rowSearchSlot.width + Theme.space10
                y: Theme.space8
                width: viewSwitch.implicitWidth
                height: Theme.controlHeight
            }
        }

        Flickable {
            id: content
            anchors { left: parent.left; right: parent.right; top: toolsRow.bottom; bottom: parent.bottom }
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: width
            contentHeight: column.height + Theme.space16
            ScrollBar.vertical: ScrollThumb {}

            // 点空白处收起键盘。在内容下层
            MouseArea {
                width: content.width
                height: Math.max(content.height, content.contentHeight)
                onClicked: search.releaseFocus()
            }

            Column {
                id: column
                width: content.width

                // 子文件夹一行，可以左右滑，滑到页面边
                Flickable {
                    id: folderStrip
                    width: parent.width
                    height: Theme.space8 + Theme.folderChipHeight + Theme.space2
                    visible: !page.searching
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    flickableDirection: Flickable.HorizontalFlick
                    contentWidth: folderRow.width + 2 * Theme.space16
                    contentHeight: height

                    Row {
                        id: folderRow
                        x: Theme.space16
                        y: Theme.space8
                        spacing: Theme.space8

                        IconButton {
                            id: newFolderButton
                            size: Theme.folderChipHeight
                            iconSize: Theme.folderChipIconSize
                            iconColor: Theme.text2
                            backgroundInset: 0
                            iconName: "folder-plus"
                            tip: "新建文件夹"
                            onClicked: folderNameDialog.createIn(page.library.currentFolderId)

                            background: Shape {
                                preferredRendererType: Shape.CurveRenderer

                                ShapePath {
                                    strokeColor: Theme.borderStrong
                                    strokeWidth: Theme.lineWidth
                                    strokeStyle: ShapePath.DashLine
                                    dashPattern: Theme.folderChipDashes
                                    fillColor: newFolderButton.down ? Theme.surface2 : "transparent"

                                    PathRectangle {
                                        x: Theme.lineWidth / 2
                                        y: Theme.lineWidth / 2
                                        width: newFolderButton.width - Theme.lineWidth
                                        height: newFolderButton.height - Theme.lineWidth
                                        radius: Theme.radiusCard
                                    }
                                }
                            }
                        }

                        Repeater {
                            id: folderRepeater
                            model: page.library.subfolders

                            delegate: FolderChip {
                                id: chip

                                required property int folderId

                                maximumWidth: page.width - 2 * Theme.space16
                                onClicked: page.library.openFolder(folderId)
                                onPressAndHold: page.showFolderMenu(folderId, name, chip)
                            }
                        }
                    }
                }

                // “文件 N”和排序
                Item {
                    x: Theme.space16
                    width: parent.width - 2 * Theme.space16
                    height: Theme.sortRowHeight
                    visible: page.searching || page.fileCount > 0

                    Row {
                        height: parent.height
                        spacing: Theme.space6

                        AppText {
                            height: parent.height
                            text: page.searching ? "搜索结果" : "文件"
                            color: Theme.text2
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.DemiBold
                        }
                        AppText {
                            height: parent.height
                            text: page.fileCount
                            color: Theme.text3
                            font.pixelSize: Theme.fontSmall
                        }
                    }

                    // 按下时的底色向两边多出一点，字仍和内容区的右边对齐
                    ActionButton {
                        id: sortButton
                        anchors { right: parent.right; rightMargin: -Theme.space8 }
                        implicitHeight: Theme.sortRowHeight
                        leftPadding: Theme.space8
                        rightPadding: Theme.space8
                        kind: "ghost"
                        iconName: "sort"
                        trailingIconName: "chev-down"
                        fontSize: Theme.fontSmall
                        text: AppSettings.sortKey === "time" ? "导入时间"
                              : AppSettings.sortKey === "size" ? "大小" : "名称"
                        onClicked: {
                            search.releaseFocus()
                            sortMenu.popup(sortButton, sortButton.width - Theme.space8 - sortMenu.width,
                                           sortButton.height - Theme.space2)
                        }
                    }
                }

                Grid {
                    id: grid

                    readonly property real cardWidth: Math.floor((width - (columns - 1) * columnSpacing) / columns)

                    x: Theme.space16
                    width: parent.width - 2 * Theme.space16
                    // 列数跟着宽度走，卡片在各种大小的屏幕上差不多一样大；常见手机上竖屏 2 列、横屏 4 列
                    columns: Math.max(2, Math.floor((width + columnSpacing)
                                                    / (Theme.phoneCardMinWidth + columnSpacing)))
                    columnSpacing: Theme.phoneCardGap
                    rowSpacing: Theme.phoneCardGap
                    visible: page.isGrid && page.fileCount > 0

                    Repeater {
                        id: gridRepeater
                        model: page.isGrid ? page.library.files : null

                        delegate: PhoneFileCard {
                            width: grid.cardWidth
                            searching: page.searching
                            onOpenRequested: fileId => page.openFile(fileId)
                            onMenuRequested: (fileId, anchor) => page.showFileMenu(fileId, anchor)
                        }
                    }
                }

                Column {
                    width: parent.width
                    visible: !page.isGrid && page.fileCount > 0

                    Repeater {
                        id: listRepeater
                        model: page.isGrid ? null : page.library.files

                        delegate: PhoneFileRow {
                            width: column.width
                            searching: page.searching
                            onOpenRequested: fileId => page.openFile(fileId)
                            onMenuRequested: (fileId, anchor) => page.showFileMenu(fileId, anchor)
                        }
                    }
                }

                Item {
                    x: Theme.space16
                    width: parent.width - 2 * Theme.space16
                    height: Theme.space14 + emptyState.height
                    visible: emptyState.needed

                    EmptyState {
                        id: emptyState

                        readonly property bool libraryEmpty: page.library.currentFolderId === 0
                                                             && page.library.totalFileCount === 0
                        readonly property bool needed: page.fileCount === 0
                                                       && (page.searching || folderRepeater.count === 0 || libraryEmpty)

                        anchors.bottom: parent.bottom
                        width: parent.width
                        iconName: page.searching ? "search" : libraryEmpty ? "cube" : "folder"
                        title: page.searching ? "没有找到匹配的文件"
                                              : libraryEmpty ? "文件库还是空的" : "这个文件夹是空的"
                        description: page.searching ? "搜索按文件名在整个文件库里查找，换个词试试"
                                     : libraryEmpty ? "点“导入”，从手机里选 STEP 文件"
                                                    : "点“导入”，从手机里选 STEP 文件，就会放进这个文件夹"
                        canImport: !page.searching
                        onImportRequested: importDialog.open()
                    }
                }
            }
        }

        Column {
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: Theme.space16 }
            width: Math.min(parent.width - 2 * Theme.space16, Theme.bannerMaxWidth)
            spacing: Theme.space8

            // 点在提示条上不能穿到下面的文件上去（手机上点一下就是打开）
            MessageBanner {
                width: parent.width
                isError: false
                message: page.library.noticeText
                onDismissed: page.library.clearNotice()
                onMessageChanged: noticeTimer.restart()

                MouseArea {
                    anchors.fill: parent
                    z: -1
                }
            }
            MessageBanner {
                width: parent.width
                message: page.library.errorText
                onDismissed: page.library.clearError()

                MouseArea {
                    anchors.fill: parent
                    z: -1
                }
            }
        }
    }

    // 搜索框和切换各只有一个，转屏时换个地方放，输入的内容和焦点不丢
    SearchBox {
        id: search
        parent: page.landscape ? barSearchSlot : rowSearchSlot
        y: Math.round((parent.height - height) / 2)
        width: parent.width
        height: page.landscape ? Theme.compactSearchHeight : Theme.controlHeight
        value: page.library.searchText
        placeholderText: "搜索文件名"
        onValueEdited: text => page.library.searchText = text
    }
    SegmentedControl {
        id: viewSwitch
        parent: page.landscape ? barSwitchSlot : rowSwitchSlot
        x: page.landscape ? Theme.space10 : 0
        y: Math.round((parent.height - height) / 2)
        options: [{ value: "grid", icon: "grid", tip: "网格" }, { value: "list", icon: "list", tip: "列表" }]
        value: AppSettings.viewMode
        onPicked: value => AppSettings.viewMode = value
    }

    PhoneSettingsPage {
        anchors.fill: parent
        visible: page.settingsOpen
        library: page.library
        parseStats: page.parseStats
        landscape: page.landscape
        onBackRequested: page.settingsOpen = false
    }

    Timer {
        id: noticeTimer
        interval: Theme.noticeDuration
        onTriggered: page.library.clearNotice()
    }

    FileDialog {
        id: importDialog
        title: "导入 STEP 文件"
        fileMode: FileDialog.OpenFiles
        // STEP 没有标准的 MIME 类型，安卓上按扩展名过滤会让文件选不中，改为选完后检查
        nameFilters: Qt.platform.os === "android" ? [] : ["STEP 文件 (*.step *.stp)"]
        onAccepted: page.library.importFiles(selectedFiles)
    }

    // 菜单关闭时会把焦点还给原来的控件，打开对话框要等它关完
    PopupMenu {
        id: fileMenu

        property int fileId: 0

        MenuEntry {
            text: "打开"
            iconName: "cube"
            onTriggered: page.openFile(fileMenu.fileId)
        }
        MenuEntry {
            text: "重命名"
            iconName: "pencil"
            onTriggered: Qt.callLater(fileNameDialog.rename, fileMenu.fileId)
        }
        MenuEntry {
            text: "移动到…"
            iconName: "move"
            onTriggered: Qt.callLater(moveDialog.show, fileMenu.fileId)
        }
        MenuRule {}
        MenuEntry {
            text: "删除"
            iconName: "trash"
            danger: true
            onTriggered: Qt.callLater(page.askDeleteFile, fileMenu.fileId)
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

    PopupMenu {
        id: sortMenu

        MenuEntry {
            text: "名称"
            iconName: AppSettings.sortKey === "name" ? "check" : ""
            onTriggered: AppSettings.sortKey = "name"
        }
        MenuEntry {
            text: "导入时间"
            iconName: AppSettings.sortKey === "time" ? "check" : ""
            onTriggered: AppSettings.sortKey = "time"
        }
        MenuEntry {
            text: "大小"
            iconName: AppSettings.sortKey === "size" ? "check" : ""
            onTriggered: AppSettings.sortKey = "size"
        }
        MenuRule {}
        MenuEntry {
            text: "升序"
            iconName: AppSettings.sortDescending ? "" : "check"
            onTriggered: AppSettings.sortDescending = false
        }
        MenuEntry {
            text: "降序"
            iconName: AppSettings.sortDescending ? "check" : ""
            onTriggered: AppSettings.sortDescending = true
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
    FileNameDialog {
        id: fileNameDialog
        library: page.library
    }
}
