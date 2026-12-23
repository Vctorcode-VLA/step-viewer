// 查看页：返回和文件信息、三维视图和浮在上面的控件、视图的键盘操作
pragma ComponentBehavior: Bound

import QtQuick
import QtQml.Models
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

    Connections {
        target: page.document
        function onChanged() {
            if (page.leaving && !page.isLoading) {
                page.leaving = false
                page.backRequested()
            }
        }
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
        AppText {
            id: nameText
            anchors { left: divider.right; leftMargin: Theme.space10; verticalCenter: parent.verticalCenter }
            width: Math.min(implicitWidth, parent.width - x - Theme.space20)
            text: page.fileName
            elide: Text.ElideMiddle
            font.pixelSize: Theme.fontDoc
            font.weight: Font.DemiBold
        }
        AppText {
            anchors {
                left: nameText.right
                leftMargin: Theme.space12
                right: parent.right
                rightMargin: Theme.space20
                baseline: nameText.baseline
            }
            text: page.summary()
            elide: Text.ElideRight
            color: Theme.text3
            font.pixelSize: Theme.fontSmall
        }
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: Theme.lineWidth
            color: Theme.border
        }
    }

    Item {
        anchors { left: parent.left; right: parent.right; top: toolbar.bottom; bottom: parent.bottom }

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
            onModelDisplayed: {
                const target = page.library.thumbnailTarget(page.fileId)
                if (target)
                    saveThumbnail(target)
            }
            onThumbnailSaved: pngFile => page.library.thumbnailSaved(pngFile)
        }

        ViewHud {
            anchors { top: parent.top; topMargin: Theme.hudTop; horizontalCenter: parent.horizontalCenter }
            visible: page.document.hasModel
            viewport: modelView
        }

        LoadingCard {
            anchors.centerIn: parent
            width: Math.min(Theme.loadingWidth, parent.width - 2 * Theme.space16)
            visible: page.isLoading
            document: page.document
            onCancelRequested: page.leave()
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
            enabled: page.visible && page.document.hasModel
            onActivated: modelData.run()
        }
    }
}
