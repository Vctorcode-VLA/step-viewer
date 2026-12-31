// 手机的查看页：顶栏、三维视图和浮在上面的条、面板区、工具按钮。
// 竖屏时工具按钮在底部、面板在它上面；横屏时工具按钮在顶栏右边、面板在左边一列
pragma ComponentBehavior: Bound

import QtQuick
import StepViewer

Item {
    id: page

    required property StepDocument document
    required property FileLibrary library
    property int fileId: 0
    property string fileName
    property bool leaving: false // 正在等读入取消完
    readonly property bool isLoading: document.state === StepDocument.Loading
    signal backRequested()

    property bool treeOpen: false // 手机上不记住，每次打开文件时是关的
    property bool treeFull: false // 只在竖屏有用
    property bool meshNoticeDismissed: false
    readonly property bool landscape: width > height

    // 面板区里显示哪几块。装配树开着时独占
    readonly property bool treeShown: treeOpen && assemblyTree.instanceCount > 0
    readonly property bool measureShown: document.hasModel && measureTool.active && !treeShown
    readonly property bool sectionShown: document.hasModel && modelView.sectionEnabled && !treeShown

    // 几何：“中间”指顶栏和底部工具栏之间，横屏没有底部工具栏
    readonly property int barHeight: landscape ? Theme.topBarLandscapeHeight : Theme.topBarHeight
    readonly property real middleHeight: height - barHeight - (landscape ? 0 : Theme.bottomBarHeight)
    readonly property bool columnShown: landscape && (treeShown || measureShown || sectionShown)
    readonly property real panelWidth: landscape ? Theme.sheetColumnWidth - Theme.lineWidth : width
    readonly property real sectionHeight: sectionShown ? sectionSheet.implicitHeight : 0
    readonly property real measureHeight: !measureShown ? 0
        : landscape ? middleHeight - sectionHeight
        : Math.min(measureSheet.implicitHeight,
                   Math.max(0, middleHeight - sectionHeight - Theme.measureViewMinHeight))
    readonly property real halfTreeHeight: Math.round(middleHeight * Theme.treeSheetFraction)
    // 装配树开着时“已隐藏”的提示收起，选择条挪到树的最下面
    readonly property bool hiddenBarShown: document.hasModel && assemblyTree.hiddenCount > 0
                                           && !assemblyTree.isolating && !treeShown
    readonly property bool selectionInView: assemblyTree.hasSelection && !treeShown

    // 读入中要等它停下才能回到文件库
    function leave() {
        if (isLoading) {
            leaving = true
            document.cancel()
        } else {
            backRequested()
        }
    }

    // 返回键。查看页总有可以退的一层，所以一律返回 true
    function handleBack() {
        if (viewMenu.visible)
            viewMenu.close()
        else if (treeShown)
            closeTree()
        else if (!document.cancelling)
            leave()
        return true
    }

    function closeTree() {
        treeOpen = false
        treeFull = false
    }

    function summary() {
        if (!document.hasModel)
            return ""
        const triangles = document.triangleCount > 10000 ? `${Math.round(document.triangleCount / 10000)} 万`
                                                          : `${document.triangleCount}`
        return `零件 ${document.partCount} · 实例 ${document.instanceCount} · 三角形 ${triangles}`
    }

    // 显示会不完整时的提示，没有问题时为空
    function meshNotice() {
        if (!document.hasModel)
            return ""
        const notes = []
        if (document.facesWithoutMesh > 0)
            notes.push(`${document.facesWithoutMesh} 个面没有划出网格，显示会有缺口`)
        if (document.failedPartCount > 0)
            notes.push(`${document.failedPartCount} 个零件转换失败，没有显示`)
        return notes.join("；")
    }

    onFileIdChanged: {
        leaving = false // 等取消时换了文件（从别的应用交来的），就不再退回文件库
        closeTree()
        viewMenu.close()
        meshNoticeDismissed = false
    }
    onLandscapeChanged: {
        viewMenu.close()
        treeFull = false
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

    // 浮层下面垫一层：点在浮层的空白处不能穿到视图上去取消选择
    component PointerShield: MouseArea {
        anchors.fill: parent
        z: -1
    }

    component Tool: PhoneToolButton {
        readonly property ToolButtons group: parent as ToolButtons

        width: group?.buttonWidth ?? 0
        height: group?.height ?? 0
        inTopBar: group?.inTopBar ?? false
        enabled: page.document.hasModel
    }

    // 六个工具按钮，竖屏时在底部工具栏，横屏时在顶栏
    component ToolButtons: Row {
        property bool inTopBar: false
        property real buttonWidth

        Tool {
            text: "装配树"
            iconName: "panel"
            enabled: page.document.hasModel && assemblyTree.instanceCount > 0
            engaged: page.treeShown
            onClicked: {
                if (page.treeOpen)
                    page.closeTree()
                else
                    page.treeOpen = true
            }
        }
        Tool {
            text: "适合窗口"
            iconName: "fit"
            onClicked: modelView.fitToView()
        }
        Tool {
            text: "文件颜色"
            iconName: "palette"
            engaged: AppSettings.fileColorsShown
            onClicked: AppSettings.fileColorsShown = !AppSettings.fileColorsShown
        }
        Tool {
            text: "剖切"
            iconName: "section"
            engaged: modelView.sectionEnabled
            onClicked: {
                modelView.sectionEnabled = !modelView.sectionEnabled
                if (modelView.sectionEnabled)
                    page.closeTree() // 否则新开的面板看不到
            }
        }
        Tool {
            text: "测量"
            iconName: "measure"
            engaged: measureTool.active
            onClicked: {
                measureTool.active = !measureTool.active
                if (measureTool.active)
                    page.closeTree()
            }
        }
        Tool {
            text: "视图定向"
            iconName: "cube"
            engaged: viewMenu.visible
            // 菜单开着时点这里，菜单已经因为点在它外面关掉，按钮收不到这一下
            onClicked: viewMenu.open()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.surface
    }

    PhoneTopBar {
        id: topBar
        width: parent.width
        height: page.barHeight
        backEnabled: !page.document.cancelling
        title: page.fileName
        subtitle: page.summary()
        onBackRequested: page.leave()

        IconButton {
            anchors.verticalCenter: parent.verticalCenter
            iconName: "undo"
            tip: "撤回"
            enabled: assemblyTree.canUndo
            onClicked: assemblyTree.undo()
        }
        IconButton {
            anchors.verticalCenter: parent.verticalCenter
            iconName: "redo"
            tip: "重做"
            enabled: assemblyTree.canRedo
            onClicked: assemblyTree.redo()
        }
        Item {
            visible: page.landscape
            width: Theme.lineWidth + 2 * Theme.barDividerMargin
            height: parent.height

            Rectangle {
                anchors.centerIn: parent
                width: Theme.lineWidth
                height: Theme.barDividerHeight
                color: Theme.border
            }
        }
        ToolButtons {
            visible: page.landscape
            height: parent.height
            inTopBar: true
            buttonWidth: Theme.topBarToolWidth
        }
    }

    // 三维视图和浮在它上面的东西
    Item {
        id: viewArea
        x: page.columnShown ? Theme.sheetColumnWidth : 0
        y: page.barHeight
        width: page.width - x
        // 装配树拉满时盖在视图上面，视图保持半高时的大小
        height: page.landscape ? page.middleHeight
                : page.middleHeight - (page.treeShown ? page.halfTreeHeight
                                                      : page.sectionHeight + page.measureHeight)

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
            useFileColors: AppSettings.fileColorsShown
            touchInput: Theme.phone
            onModelDisplayed: {
                const target = page.library.thumbnailTarget(page.fileId)
                if (target)
                    saveThumbnail(target)
            }
            onThumbnailSaved: pngFile => page.library.thumbnailSaved(pngFile)
        }

        MeasureOverlay {
            anchors.fill: modelView
            visible: measureTool.active
            measure: measureTool
        }

        IsolateBar {
            x: page.landscape ? Theme.space8 : Math.round((parent.width - width) / 2)
            y: page.landscape ? Theme.space8 : Theme.space10
            visible: assemblyTree.isolating
            label: assemblyTree.isolateLabel
            maximumWidth: parent.width - 2 * Theme.space8
            onExitRequested: assemblyTree.exitIsolate()

            PointerShield {}
        }

        HiddenBar {
            x: page.landscape ? Theme.space8 : Math.round((parent.width - width) / 2)
            y: page.landscape ? Theme.space8 : Theme.space10
            visible: page.hiddenBarShown
            count: assemblyTree.hiddenCount
            onShowAllRequested: assemblyTree.showAll()
        }

        LoadingCard {
            anchors.centerIn: parent
            width: Math.min(Theme.loadingWidth, parent.width - 2 * Theme.space16)
            visible: page.isLoading
            document: page.document
            onCancelRequested: page.leave()

            PointerShield {}
        }

        // 提示在视图底部，选择条在视图上时在它上面
        Column {
            anchors {
                horizontalCenter: parent.horizontalCenter
                bottom: parent.bottom
                bottomMargin: page.selectionInView ? Theme.selectionBarHeight + 2 * Theme.space8 : Theme.space8
            }
            width: Math.min(parent.width - 2 * Theme.space8, Theme.bannerMaxWidth)
            spacing: Theme.space8

            MessageBanner {
                width: parent.width
                isError: false
                iconName: "warn" // 是要留意的事，不是“已完成”
                message: page.meshNoticeDismissed ? "" : page.meshNotice()
                onDismissed: page.meshNoticeDismissed = true

                PointerShield {}
            }
            MessageBanner {
                width: parent.width
                message: modelView.renderError || page.document.errorText || page.library.errorText
                dismissable: modelView.renderError.length === 0 // 不能绘制时没有可恢复的操作，提示一直保留
                onDismissed: {
                    page.document.clearError()
                    page.library.clearError()
                }

                PointerShield {}
            }
        }
    }

    // 横屏时左边一列的底色和右边的分隔线
    Rectangle {
        y: page.barHeight
        width: Theme.sheetColumnWidth
        height: page.middleHeight
        visible: page.columnShown
        color: Theme.surface

        Rectangle {
            anchors.right: parent.right
            width: Theme.lineWidth
            height: parent.height
            color: Theme.border
        }
    }

    // 测量在上、剖切在下
    PhoneMeasureSheet {
        id: measureSheet
        y: page.landscape ? page.barHeight : page.barHeight + page.middleHeight - page.sectionHeight - height
        width: page.panelWidth
        height: page.measureHeight
        visible: page.measureShown
        measure: measureTool
        landscape: page.landscape
        topLineShown: !page.landscape
    }

    PhoneSectionSheet {
        id: sectionSheet
        y: page.barHeight + page.middleHeight - height
        width: page.panelWidth
        height: implicitHeight
        visible: page.sectionShown
        viewport: modelView
        landscape: page.landscape
        onEditingFinished: modelView.forceActiveFocus()
    }

    PhoneTreeSheet {
        id: treeSheet
        y: page.barHeight + page.middleHeight - height
        width: page.panelWidth
        height: page.landscape || page.treeFull ? page.middleHeight : page.halfTreeHeight
        visible: page.treeShown
        assembly: assemblyTree
        landscape: page.landscape
        full: page.treeFull
        bottomReserve: assemblyTree.hasSelection ? Theme.selectionBarHeight + 2 * Theme.space8 : 0
        onInteracted: modelView.forceActiveFocus() // 搜索框因此失去焦点，键盘收起
        onFullToggled: page.treeFull = !page.treeFull
    }

    // 总在左下角：平时在视图上，装配树开着时在树的最下面
    SelectionBar {
        readonly property Item holder: page.treeShown ? treeSheet : viewArea
        readonly property real maximumWidth: Math.min(Theme.selectionBarMaxWidth, holder.width - 2 * Theme.space8)

        x: holder.x + Theme.space8
        y: holder.y + holder.height - Theme.space8 - height
        // 横屏在视图上时按内容定宽，其余情况占满
        width: page.landscape && !page.treeShown ? Math.min(implicitWidth, maximumWidth) : maximumWidth
        visible: assemblyTree.hasSelection
        assembly: assemblyTree
        nameShown: !(page.landscape && page.treeShown) // 这时条宽不到 300，四个按钮之外放不下
        onZoomRequested: modelView.zoomToSelection()
    }

    ToolButtons {
        id: bottomTools
        y: page.height - height
        width: page.width
        height: Theme.bottomBarHeight - Theme.lineWidth
        visible: !page.landscape
        buttonWidth: width / 6
    }
    Rectangle {
        y: bottomTools.y - height
        width: page.width
        height: Theme.lineWidth
        visible: !page.landscape
        color: Theme.border
    }

    ViewDirectionMenu {
        id: viewMenu
        viewport: modelView
        // 视图的右下角；横屏时在右上角，贴着顶栏上的按钮
        x: viewArea.x + viewArea.width - width - Theme.space8
        y: page.landscape ? viewArea.y + Theme.space8 : viewArea.y + viewArea.height - height - Theme.space8
    }
}
