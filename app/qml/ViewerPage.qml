// 查看页：返回和文件信息、装配树、三维视图和浮在上面的控件、加工区一栏、右键菜单、键盘操作
pragma ComponentBehavior: Bound

import QtQuick
import QtQml.Models
import QtQuick.Controls.Basic
import StepViewer

Item {
    id: page

    required property StepDocument document
    required property FileLibrary library
    required property MachiningZones machining
    required property MachiningDialogs machiningDialogs
    property int fileId: 0
    property string fileName
    property bool leaving: false // 正在等读入取消完
    readonly property bool isLoading: document.state === StepDocument.Loading
    readonly property bool panelShown: AppSettings.assemblyPanelVisible && assemblyTree.instanceCount > 0
    readonly property bool popupOpen: contextMenu.visible || hud.menuOpen
    // 选择、隐藏和撤回的键盘操作是否有效
    readonly property bool canEditSelection: visible && document.hasModel && !popupOpen
                                             && !inputEditing
    // 正在页面上的某个输入框里输入。页面的快捷键会先于输入框拿走回车、Esc、Tab 和方向键
    readonly property bool inputEditing: assemblyPanel.searchEditing || sectionBar.editing || machiningPanel.editing
    signal backRequested()

    // 读入中要等它停下才能回到文件库
    function leave() {
        if (isLoading) {
            leaving = true
            document.cancel()
        } else {
            backRequested()
        }
    }

    function summary() {
        if (!document.hasModel)
            return ""
        const triangles = document.triangleCount > 10000 ? `${Math.round(document.triangleCount / 10000)} 万`
                                                          : `${document.triangleCount}`
        let text = `零件 ${document.partCount} · 实例 ${document.instanceCount} · 三角形 ${triangles}`
        if (document.facesWithoutMesh > 0)
            text += `；${document.facesWithoutMesh} 个面没有划出网格，显示会有缺口`
        if (document.failedPartCount > 0)
            text += `；${document.failedPartCount} 个零件转换失败，没有显示`
        return text
    }

    // 开在 item 里的 (x, y) 处。条目在打开时定下来，关闭过程中不再变
    function showContextMenu(item, x, y, forBlankArea) {
        contextMenu.forBlankArea = forBlankArea
        contextMenu.allHidden = assemblyTree.selectionAllHidden
        contextMenu.allTransparent = assemblyTree.selectionAllTransparent
        const position = item.mapToItem(page, x, y)
        contextMenu.popup(page, position.x, position.y)
    }

    // 选中的零件，拖进加工区或从菜单加入时用。带上文件的 id：在新建加工区的对话框里填写时，
    // 从别的应用可能交来另一个文件，零件的序号就不对了
    function selectedParts() {
        const source = fileId
        return assemblyTree.selectedParts().map(partIndex => ({ fileId: source, partIndex }))
    }

    function addToZone(zoneId, parts) {
        const indexes = parts.filter(part => part.fileId === fileId).map(part => part.partIndex)
        if (indexes.length > 0)
            machining.addParts(zoneId, fileId, indexes)
        AppSettings.machiningPanelVisible = true // 一栏收起时看不到结果
    }

    // 从装配树拖出：拖的是全部选中的，被拖的没选中时先只选中它
    function startPartDrag(node, name, handler) {
        if (!assemblyTree.isSelected(node))
            assemblyTree.select(node, false)
        dragGhost.start(handler, selectedParts(), name, "")
    }

    // 浮层下面垫一层：点在浮层的空白处不能穿到视图上去取消选择或弹出菜单。中键和滚轮照常穿过
    component PointerShield: MouseArea {
        anchors.fill: parent
        z: -1
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: true
    }

    // 按 shown 决定是否出现；不出现的条目不占高度
    component ContextEntry: MenuEntry {
        property bool shown: true
        visible: shown
        enabled: shown // 否则键盘上下移动时会停在看不见的条目上
        height: shown ? implicitHeight : 0
    }

    Connections {
        target: page.document
        function onChanged() {
            if (page.leaving && !page.isLoading) {
                page.leaving = false
                page.backRequested()
            }
        }
    }

    AssemblyTree {
        id: assemblyTree
        document: page.document
        useFileColors: AppSettings.fileColorsShown
    }

    MeasureTool {
        id: measureTool
        document: page.document
        assembly: assemblyTree
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.surface
    }
    Rectangle {
        width: parent.width
        height: Theme.lineWidth
        color: Theme.border
    }

    Item {
        id: toolbar
        anchors { left: parent.left; right: parent.right; top: parent.top; topMargin: Theme.lineWidth }
        height: Theme.toolbarHeight

        ActionButton {
            id: backButton
            anchors { left: parent.left; leftMargin: Theme.space20; verticalCenter: parent.verticalCenter }
            kind: "ghost"
            iconName: "back"
            text: "文件库"
            enabled: !page.document.cancelling
            onClicked: page.leave()
        }
        Rectangle {
            id: divider
            anchors { left: backButton.right; leftMargin: Theme.space10; verticalCenter: parent.verticalCenter }
            width: Theme.lineWidth
            height: Theme.separatorHeight
            color: Theme.border
        }
        IconButton {
            id: panelButton
            anchors { left: divider.right; leftMargin: Theme.space10; verticalCenter: parent.verticalCenter }
            iconName: "panel"
            enabled: assemblyTree.instanceCount > 0
            engaged: page.panelShown
            tip: "装配树（F9）"
            onClicked: AppSettings.assemblyPanelVisible = !AppSettings.assemblyPanelVisible
        }
        Rectangle {
            id: historyDivider
            anchors { left: panelButton.right; leftMargin: Theme.space10; verticalCenter: parent.verticalCenter }
            width: Theme.lineWidth
            height: Theme.separatorHeight
            color: Theme.border
        }
        IconButton {
            id: undoButton
            anchors { left: historyDivider.right; leftMargin: Theme.space10; verticalCenter: parent.verticalCenter }
            iconName: "undo"
            enabled: assemblyTree.canUndo
            tip: "撤回（Ctrl+Z）"
            onClicked: assemblyTree.undo()
        }
        IconButton {
            id: redoButton
            anchors { left: undoButton.right; leftMargin: Theme.space4; verticalCenter: parent.verticalCenter }
            iconName: "redo"
            enabled: assemblyTree.canRedo
            tip: "重做（Ctrl+Y）"
            onClicked: assemblyTree.redo()
        }
        AppText {
            id: nameText
            anchors { left: redoButton.right; leftMargin: Theme.space10; verticalCenter: parent.verticalCenter }
            width: Math.min(implicitWidth, machiningButton.x - x - Theme.space10)
            text: page.fileName
            elide: Text.ElideMiddle
            font.pixelSize: Theme.fontDoc
            font.weight: Font.DemiBold
        }
        AppText {
            anchors {
                left: nameText.right
                leftMargin: Theme.space12
                right: machiningButton.left
                rightMargin: Theme.space10
                baseline: nameText.baseline
            }
            text: page.summary()
            elide: Text.ElideRight
            color: Theme.text3
            font.pixelSize: Theme.fontSmall
        }
        IconButton {
            id: machiningButton
            anchors { right: parent.right; rightMargin: Theme.space20; verticalCenter: parent.verticalCenter }
            iconName: "panel-right"
            engaged: AppSettings.machiningPanelVisible
            tip: "加工区"
            onClicked: AppSettings.machiningPanelVisible = !AppSettings.machiningPanelVisible
        }
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: Theme.lineWidth
            color: Theme.border
        }
    }

    AssemblyPanel {
        id: assemblyPanel
        anchors { left: parent.left; top: toolbar.bottom; bottom: parent.bottom }
        width: Theme.assemblyPanelWidth
        visible: page.panelShown
        assembly: assemblyTree
        onInteracted: page.forceActiveFocus() // 搜索框因此失去焦点
        onMenuRequested: (item, x, y) => page.showContextMenu(item, x, y, false)
        onDragStarted: (node, name, handler) => page.startPartDrag(node, name, handler)
    }

    MachiningPanel {
        id: machiningPanel
        anchors { right: parent.right; top: toolbar.bottom; bottom: parent.bottom }
        visible: AppSettings.machiningPanelVisible
        headerHeight: Theme.machiningViewerHeaderHeight
        machining: page.machining
        dialogs: page.machiningDialogs
    }

    Item {
        anchors {
            left: page.panelShown ? assemblyPanel.right : parent.left
            right: AppSettings.machiningPanelVisible ? machiningPanel.left : parent.right
            top: toolbar.bottom
            bottom: parent.bottom
        }

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: Theme.viewportTop }
                GradientStop { position: 1; color: Theme.viewportBottom }
            }
        }

        // 不放任何可见的子项：存缩略图时会一起抓进去
        ModelViewportItem {
            id: modelView
            anchors.fill: parent
            document: page.document
            assembly: assemblyTree
            measure: measureTool
            highlightColor: Theme.accent
            occludedHighlightOpacity: Theme.occludedHighlightOpacity
            useFileColors: AppSettings.fileColorsShown
            onModelDisplayed: {
                const target = page.library.thumbnailTarget(page.fileId)
                if (target)
                    saveThumbnail(target)
            }
            onThumbnailSaved: pngFile => page.library.thumbnailSaved(pngFile)
            onContextMenuRequested: (position, node) => {
                if (node < 0) {
                    assemblyTree.clearSelection()
                } else {
                    if (!assemblyTree.isSelected(node))
                        assemblyTree.select(node, false)
                    assemblyTree.reveal(node)
                }
                page.showContextMenu(modelView, position.x, position.y, node < 0)
            }
        }

        MeasureOverlay {
            anchors.fill: modelView
            visible: measureTool.active
            measure: measureTool
        }

        PartAxesOverlay {
            anchors.fill: modelView
            clip: true // 原点可能在视图外
            visible: modelView.hasSelectionAxes && !measureTool.active
            viewport: modelView
        }

        ViewHud {
            id: hud
            anchors { top: parent.top; topMargin: Theme.hudTop; horizontalCenter: parent.horizontalCenter }
            visible: page.document.hasModel
            viewport: modelView
            measure: measureTool

            PointerShield {}
        }

        SectionBar {
            id: sectionBar
            anchors { top: hud.bottom; topMargin: Theme.space10; horizontalCenter: parent.horizontalCenter }
            visible: page.document.hasModel && modelView.sectionEnabled
            viewport: modelView
            onEditingFinished: page.forceActiveFocus()

            PointerShield {}
        }

        IsolateBar {
            id: isolateBar
            anchors {
                top: sectionBar.visible ? sectionBar.bottom : hud.bottom
                topMargin: Theme.space10
                horizontalCenter: parent.horizontalCenter
            }
            visible: assemblyTree.isolating
            label: assemblyTree.isolateLabel
            onExitRequested: assemblyTree.exitIsolate()

            PointerShield {}
        }

        MeasurePanel {
            // 在视图右上角；工具条、剖切条或孤立提示条伸进这一列时让到它下面
            function topBelow(bar) {
                return bar.visible && bar.x + bar.width > x - Theme.space8 ? bar.y + bar.height + Theme.space10
                                                                            : Theme.hudTop
            }

            anchors {
                top: parent.top
                topMargin: Math.max(topBelow(hud), topBelow(sectionBar), topBelow(isolateBar))
                right: parent.right
                rightMargin: Theme.hudTop
            }
            visible: page.document.hasModel && measureTool.active
            measure: measureTool

            PointerShield {}
        }

        LoadingCard {
            anchors.centerIn: parent
            width: Math.min(Theme.loadingWidth, parent.width - 2 * Theme.space16)
            visible: page.isLoading
            document: page.document
            onCancelRequested: page.leave()

            PointerShield {}
        }

        MessageBanner {
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: Theme.space16 }
            width: Math.min(parent.width - 2 * Theme.space16, Theme.bannerMaxWidth)
            message: modelView.renderError || page.document.errorText || page.library.errorText
            dismissable: modelView.renderError.length === 0 // 不能绘制时没有可恢复的操作，提示一直保留
            onDismissed: {
                page.document.clearError()
                page.library.clearError()
            }

            PointerShield {}
        }
    }

    // 声明在加工区一栏和视图后面，画在它们上面
    FileDragGhost {
        id: dragGhost
        dragKey: "step-viewer/assembly-parts"
        unit: "种零件"
        addToZone: page.addToZone
    }

    // 树上和模型上共用的右键菜单
    PopupMenu {
        id: contextMenu

        property bool forBlankArea: false  // 模型旁的空白处
        property bool allHidden: false // 选中的全部已隐藏
        property bool allTransparent: false // 选中的全部已透明

        // “加入加工区”这一项由它生成，文字取自子菜单的 title
        delegate: SubmenuEntry {
            iconName: "box"
            visible: !contextMenu.forBlankArea
            enabled: !contextMenu.forBlankArea // 否则键盘上下移动时会停在看不见的条目上
            height: contextMenu.forBlankArea ? 0 : implicitHeight
        }

        ContextEntry {
            shown: !contextMenu.forBlankArea && !contextMenu.allHidden
            text: "隐藏"
            iconName: "eye-off"
            keyHint: "Tab"
            onTriggered: assemblyTree.setSelectionHidden(true)
        }
        ContextEntry {
            shown: !contextMenu.forBlankArea && contextMenu.allHidden
            text: "显示"
            iconName: "eye"
            keyHint: "Shift+Tab"
            onTriggered: assemblyTree.setSelectionHidden(false)
        }
        ContextEntry {
            shown: !contextMenu.forBlankArea
            text: "孤立"
            iconName: "isolate"
            onTriggered: assemblyTree.isolateSelection()
        }
        ContextEntry {
            shown: !contextMenu.forBlankArea && !contextMenu.allHidden && !contextMenu.allTransparent
            text: "透明"
            iconName: "transparent"
            onTriggered: assemblyTree.setSelectionTransparent(true)
        }
        ContextEntry {
            shown: !contextMenu.forBlankArea && !contextMenu.allHidden && contextMenu.allTransparent
            text: "取消透明"
            iconName: "opaque"
            onTriggered: assemblyTree.setSelectionTransparent(false)
        }
        ContextEntry {
            shown: !contextMenu.forBlankArea && !contextMenu.allHidden
            text: "缩放到所选"
            iconName: "zoom-sel"
            onTriggered: modelView.zoomToSelection()
        }
        MenuRule {
            visible: !contextMenu.forBlankArea
            height: contextMenu.forBlankArea ? 0 : implicitHeight
        }
        AddToZoneMenu {
            machining: page.machining
            onZonePicked: zoneId => page.addToZone(zoneId, page.selectedParts())
            onNewZoneRequested: {
                const parts = page.selectedParts()
                page.machiningDialogs.newZoneThen(zoneId => page.addToZone(zoneId, parts))
            }
        }
        MenuRule {
            visible: !contextMenu.forBlankArea
            height: contextMenu.forBlankArea ? 0 : implicitHeight
        }
        ContextEntry {
            text: "显示全部"
            iconName: "eye"
            enabled: assemblyTree.hiddenCount > 0
            onTriggered: assemblyTree.showAll()
        }
        ContextEntry {
            shown: contextMenu.forBlankArea
            text: "适合窗口"
            iconName: "fit"
            keyHint: "F"
            onTriggered: modelView.fitToView()
        }
    }

    // 键盘操作与 SolidWorks 一致。用窗口级快捷键，点过按钮、焦点不在视图上时也有效
    Instantiator {
        model: [
            { keys: "F", run: () => modelView.fitToView() },
            { keys: "Left", run: () => modelView.turnView(-15, 0, 0) },
            { keys: "Right", run: () => modelView.turnView(15, 0, 0) },
            { keys: "Up", run: () => modelView.turnView(0, 15, 0) },
            { keys: "Down", run: () => modelView.turnView(0, -15, 0) },
            { keys: "Shift+Left", run: () => modelView.turnView(-90, 0, 0) },
            { keys: "Shift+Right", run: () => modelView.turnView(90, 0, 0) },
            { keys: "Shift+Up", run: () => modelView.turnView(0, 90, 0) },
            { keys: "Shift+Down", run: () => modelView.turnView(0, -90, 0) },
            { keys: "Alt+Left", run: () => modelView.turnView(0, 0, 15) },
            { keys: "Alt+Right", run: () => modelView.turnView(0, 0, -15) },
            { keys: "Ctrl+Left", run: () => modelView.panViewByStep(-1, 0) },
            { keys: "Ctrl+Right", run: () => modelView.panViewByStep(1, 0) },
            { keys: "Ctrl+Up", run: () => modelView.panViewByStep(0, 1) },
            { keys: "Ctrl+Down", run: () => modelView.panViewByStep(0, -1) },
            { keys: "Z", run: () => modelView.zoomViewByStep(-1) },
            { keys: "Shift+Z", run: () => modelView.zoomViewByStep(1) },
            { keys: "Ctrl+1", run: () => modelView.showStandardView(ModelViewportItem.FrontView) },
            { keys: "Ctrl+2", run: () => modelView.showStandardView(ModelViewportItem.BackView) },
            { keys: "Ctrl+3", run: () => modelView.showStandardView(ModelViewportItem.LeftView) },
            { keys: "Ctrl+4", run: () => modelView.showStandardView(ModelViewportItem.RightView) },
            { keys: "Ctrl+5", run: () => modelView.showStandardView(ModelViewportItem.TopView) },
            { keys: "Ctrl+6", run: () => modelView.showStandardView(ModelViewportItem.BottomView) },
            { keys: "Ctrl+7", run: () => modelView.showStandardView(ModelViewportItem.IsometricView) }
        ]
        delegate: Shortcut {
            required property var modelData
            sequence: modelData.keys
            enabled: page.visible && page.document.hasModel && !page.inputEditing
            onActivated: modelData.run()
        }
    }

    Shortcut {
        sequence: "F9"
        enabled: page.visible && page.document.hasModel
        onActivated: AppSettings.assemblyPanelVisible = !AppSettings.assemblyPanelVisible
    }
    Shortcut {
        sequences: [StandardKey.Find]
        enabled: page.visible && page.document.hasModel
        onActivated: {
            AppSettings.assemblyPanelVisible = true
            assemblyPanel.focusSearch()
        }
    }
    Shortcut {
        sequence: "Ctrl+Z"
        enabled: page.canEditSelection
        onActivated: assemblyTree.undo()
    }
    Shortcut {
        sequences: ["Ctrl+Y", "Ctrl+Shift+Z"]
        enabled: page.canEditSelection
        onActivated: assemblyTree.redo()
    }
    Shortcut {
        sequence: "Escape"
        enabled: page.canEditSelection
        onActivated: {
            if (measureTool.active)
                measureTool.active = false
            else
                assemblyTree.clearSelection()
        }
    }
    Shortcut {
        sequence: "Tab"
        enabled: page.canEditSelection && modelView.cursorInView
        onActivated: modelView.hideUnderCursor()
    }
    Shortcut {
        sequences: ["Shift+Tab", "Shift+Backtab"]
        enabled: page.canEditSelection && modelView.cursorInView
        onActivated: modelView.showUnderCursor()
    }
}
