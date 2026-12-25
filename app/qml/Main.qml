// 根窗口：在文件库页和查看页之间切换。电脑和手机各有一套页面，只建立其中一套
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

ApplicationWindow {
    id: window

    required property StepDocument document
    required property FileLibrary library
    property int viewedFileId: 0 // 正在查看的文件，0 = 没有
    property string viewedFileName
    property bool viewing: false // 显示查看页
    readonly property Item pageArea: page // 手机上弹窗按它摆，不按窗口摆
    // 只用于自检：在电脑上模拟手机的状态栏、导航条和挖孔，由 main.cpp 的 --safe-margins 给出
    property real simulatedSafeTop: 0
    property real simulatedSafeBottom: 0
    property real simulatedSafeLeft: 0
    property real simulatedSafeRight: 0

    // main.cpp 按名称调用，参数不能加类型
    function openLibraryFile(fileId) {
        if (document.state === StepDocument.Loading)
            return
        // 先关掉旧模型：否则新文件打不开时，画面仍是旧模型，却会被存成新文件的缩略图
        document.close()
        viewedFileId = fileId
        viewedFileName = library.fileName(fileId)
        viewing = true
        document.open(library.fileUrl(fileId), viewedFileName)
    }

    function showLibrary() {
        viewing = false
        viewedFileId = 0
        document.close()
        library.refreshUsage() // 打开文件可能写了缓存
    }

    // 手机的返回键。返回 false 表示没有可以退的一层，应当退出程序
    function handleBack() {
        if (!library.available)
            return false
        return phonePages.item.handleBack()
    }

    function updateCaptionColor() {
        AppSettings.setWindowCaptionColor(window, Theme.bg)
    }

    width: Theme.windowWidth
    height: Theme.windowHeight
    minimumWidth: Theme.phone ? 0 : Theme.windowMinWidth
    minimumHeight: Theme.phone ? 0 : Theme.windowMinHeight
    visible: true
    title: "STEP 查看器"
    color: Theme.bg

    SafeArea.additionalMargins {
        top: simulatedSafeTop
        bottom: simulatedSafeBottom
        left: simulatedSafeLeft
        right: simulatedSafeRight
    }

    // 返回键可能先触发快捷键，也可能直接变成关闭窗口（有弹窗或菜单开着时就是这样），两条路都接上
    onClosing: close => {
        if (Theme.phone && handleBack())
            close.accepted = false
    }
    Shortcut {
        sequences: ["Back"]
        enabled: Theme.phone
        onActivated: {
            if (!window.handleBack())
                window.close()
        }
    }

    Component.onCompleted: updateCaptionColor()

    Connections {
        target: Theme
        function onBgChanged() { window.updateCaptionColor() }
    }

    Item {
        id: page
        anchors.fill: parent
        // 安卓的窗口铺满整个屏幕，避开状态栏、导航条和挖孔
        anchors.topMargin: parent.SafeArea.margins.top
        anchors.bottomMargin: parent.SafeArea.margins.bottom
        anchors.leftMargin: parent.SafeArea.margins.left
        anchors.rightMargin: parent.SafeArea.margins.right

        // main.cpp 在窗口创建后就要找到三维视图，所以两个 Loader 都不能异步
        Loader {
            anchors.fill: parent
            active: !Theme.phone
            sourceComponent: Item {
                LibraryPage {
                    anchors.fill: parent
                    visible: window.library.available && !window.viewing
                    library: window.library
                    onOpenRequested: fileId => window.openLibraryFile(fileId)
                }
                ViewerPage {
                    anchors.fill: parent
                    visible: window.library.available && window.viewing
                    document: window.document
                    library: window.library
                    fileId: window.viewedFileId
                    fileName: window.viewedFileName
                    onBackRequested: window.showLibrary()
                }
            }
        }
        Loader {
            id: phonePages
            anchors.fill: parent
            active: Theme.phone
            sourceComponent: Item {
                function handleBack() {
                    return window.viewing ? phoneViewer.handleBack() : phoneLibrary.handleBack()
                }

                PhoneLibraryPage {
                    id: phoneLibrary
                    anchors.fill: parent
                    visible: window.library.available && !window.viewing
                    library: window.library
                    onOpenRequested: fileId => window.openLibraryFile(fileId)
                }
                PhoneViewerPage {
                    id: phoneViewer
                    anchors.fill: parent
                    visible: window.library.available && window.viewing
                    document: window.document
                    library: window.library
                    fileId: window.viewedFileId
                    fileName: window.viewedFileName
                    onBackRequested: window.showLibrary()
                }
            }
        }

        UnavailablePage {
            anchors.fill: parent
            visible: !window.library.available
            library: window.library
        }
    }
}
