// 根窗口：在文件库页和查看页之间切换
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

    function updateCaptionColor() {
        AppSettings.setWindowCaptionColor(window, Theme.bg)
    }

    width: Theme.windowWidth
    height: Theme.windowHeight
    minimumWidth: Theme.windowMinWidth
    minimumHeight: Theme.windowMinHeight
    visible: true
    title: "STEP 查看器"
    color: Theme.bg

    Component.onCompleted: updateCaptionColor()

    Connections {
        target: Theme
        function onBgChanged() { window.updateCaptionColor() }
    }

    Item {
        anchors.fill: parent
        // 安卓的窗口铺满整个屏幕，避开状态栏、导航条和挖孔
        anchors.topMargin: parent.SafeArea.margins.top
        anchors.bottomMargin: parent.SafeArea.margins.bottom
        anchors.leftMargin: parent.SafeArea.margins.left
        anchors.rightMargin: parent.SafeArea.margins.right

        LibraryPage {
            anchors.fill: parent
            visible: window.library.available && !window.viewing
            library: window.library
            onOpenRequested: fileId => window.openLibraryFile(fileId)
        }

        // main.cpp 在窗口创建后就要找到三维视图，所以不能延迟加载
        ViewerPage {
            anchors.fill: parent
            visible: window.library.available && window.viewing
            document: window.document
            library: window.library
            fileId: window.viewedFileId
            fileName: window.viewedFileName
            onBackRequested: window.showLibrary()
        }

        UnavailablePage {
            anchors.fill: parent
            visible: !window.library.available
            library: window.library
        }
    }
}
