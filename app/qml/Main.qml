import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import StepViewer

ApplicationWindow {
    id: window

    required property StepDocument document
    readonly property bool isLoading: document.state === StepDocument.Loading
    readonly property int touchTargetSize: 48

    function summary() {
        if (!document.hasModel)
            return ""
        let text = `${document.fileName}　零件 ${document.partCount}，实例 ${document.instanceCount}，三角形 ${document.triangleCount}`
        if (document.facesWithoutMesh > 0)
            text += `；${document.facesWithoutMesh} 个面没有划出网格，显示会有缺口`
        if (document.failedPartCount > 0)
            text += `；${document.failedPartCount} 个零件转换失败，没有显示`
        return text
    }

    width: 1100
    height: 750
    visible: true
    title: "STEP 查看器"

    FileDialog {
        id: fileDialog
        title: "打开 STEP 文件"
        // STEP 没有标准的 MIME 类型，安卓上按扩展名过滤会让文件选不中，改为选完后检查
        nameFilters: Qt.platform.os === "android" ? [] : ["STEP 文件 (*.step *.stp)", "所有文件 (*)"]
        onAccepted: window.document.open(selectedFile)
    }

    // 键盘操作与 SolidWorks 一致。用窗口级快捷键，点过按钮、焦点不在视图上时也有效
    Instantiator {
        model: [
            { keys: "F", run: () => viewport.fitToView() },
            { keys: "Left", run: () => viewport.turnView(-15, 0, 0) },
            { keys: "Right", run: () => viewport.turnView(15, 0, 0) },
            { keys: "Up", run: () => viewport.turnView(0, 15, 0) },
            { keys: "Down", run: () => viewport.turnView(0, -15, 0) },
            { keys: "Shift+Left", run: () => viewport.turnView(-90, 0, 0) },
            { keys: "Shift+Right", run: () => viewport.turnView(90, 0, 0) },
            { keys: "Shift+Up", run: () => viewport.turnView(0, 90, 0) },
            { keys: "Shift+Down", run: () => viewport.turnView(0, -90, 0) },
            { keys: "Alt+Left", run: () => viewport.turnView(0, 0, 15) },
            { keys: "Alt+Right", run: () => viewport.turnView(0, 0, -15) },
            { keys: "Ctrl+Left", run: () => viewport.panViewByStep(-1, 0) },
            { keys: "Ctrl+Right", run: () => viewport.panViewByStep(1, 0) },
            { keys: "Ctrl+Up", run: () => viewport.panViewByStep(0, 1) },
            { keys: "Ctrl+Down", run: () => viewport.panViewByStep(0, -1) },
            { keys: "Z", run: () => viewport.zoomViewByStep(-1) },
            { keys: "Shift+Z", run: () => viewport.zoomViewByStep(1) },
            { keys: "Ctrl+1", run: () => viewport.showStandardView(ModelViewportItem.FrontView) },
            { keys: "Ctrl+2", run: () => viewport.showStandardView(ModelViewportItem.BackView) },
            { keys: "Ctrl+3", run: () => viewport.showStandardView(ModelViewportItem.LeftView) },
            { keys: "Ctrl+4", run: () => viewport.showStandardView(ModelViewportItem.RightView) },
            { keys: "Ctrl+5", run: () => viewport.showStandardView(ModelViewportItem.TopView) },
            { keys: "Ctrl+6", run: () => viewport.showStandardView(ModelViewportItem.BottomView) },
            { keys: "Ctrl+7", run: () => viewport.showStandardView(ModelViewportItem.IsometricView) }
        ]
        delegate: Shortcut {
            required property var modelData
            sequence: modelData.keys
            enabled: window.document.hasModel
            onActivated: modelData.run()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        // 安卓的窗口铺满整个屏幕，避开状态栏、导航条和挖孔
        anchors.topMargin: parent.SafeArea.margins.top
        anchors.bottomMargin: parent.SafeArea.margins.bottom
        anchors.leftMargin: parent.SafeArea.margins.left
        anchors.rightMargin: parent.SafeArea.margins.right
        spacing: 0

        // 窄屏上文字放到按钮下面一行
        GridLayout {
            Layout.fillWidth: true
            Layout.margins: 6
            columns: window.width < 600 ? 1 : 2
            columnSpacing: 12
            rowSpacing: 4

            RowLayout {
                spacing: 6

                Button {
                    text: "打开文件"
                    enabled: !window.isLoading
                    Layout.minimumHeight: window.touchTargetSize
                    Layout.minimumWidth: 96
                    onClicked: fileDialog.open()
                }
                Button {
                    text: "适合窗口"
                    enabled: window.document.hasModel
                    Layout.minimumHeight: window.touchTargetSize
                    Layout.minimumWidth: 96
                    onClicked: viewport.fitToView()
                }
            }
            Label {
                text: window.summary()
                visible: text.length > 0
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }

        ModelViewportItem {
            id: viewport
            document: window.document
            Layout.fillWidth: true
            Layout.fillHeight: true

            DropArea {
                anchors.fill: parent
                onEntered: drag => { drag.accepted = drag.hasUrls && !window.isLoading }
                onDropped: drop => {
                    if (drop.hasUrls)
                        window.document.open(drop.urls[0])
                }
            }

            // 视图背景固定为浅色，叠在上面的文字不跟随系统的深浅色主题
            Text {
                anchors.centerIn: parent
                visible: window.document.state === StepDocument.Idle
                text: Qt.platform.os === "android" ? "点“打开文件”选择 STEP 文件"
                                                   : "点“打开文件”，或把 STEP 文件拖到这里"
                color: "#50555c"
                font.pixelSize: 16
            }
            // 可能叠在旧模型上，所以要有底色
            Rectangle {
                anchors { top: parent.top; horizontalCenter: parent.horizontalCenter; margins: 12 }
                width: Math.min(parent.width - 24, 480)
                height: loadingRow.implicitHeight + 24
                visible: window.isLoading
                radius: 6
                color: "#ffffff"
                border.color: "#b4bac2"

                RowLayout {
                    id: loadingRow
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 12 }
                    spacing: 12

                    ColumnLayout {
                        spacing: 6

                        Text {
                            text: window.document.loadingFileName
                            textFormat: Text.PlainText
                            elide: Text.ElideMiddle
                            color: "#30343a"
                            font.pixelSize: 15
                            Layout.fillWidth: true
                        }
                        Text {
                            text: `${window.document.loadingStep}…`
                            color: "#50555c"
                            font.pixelSize: 15
                            Layout.fillWidth: true
                        }
                        ProgressBar {
                            // 隐藏时不播放不确定状态的动画
                            indeterminate: window.isLoading && window.document.loadingProgress < 0
                            value: Math.max(0, window.document.loadingProgress)
                            Layout.fillWidth: true
                        }
                    }
                    Button {
                        text: "取消"
                        enabled: !window.document.cancelling
                        Layout.minimumHeight: window.touchTargetSize
                        Layout.minimumWidth: 72
                        onClicked: window.document.cancel()
                    }
                }
            }

            Rectangle {
                readonly property string message: viewport.renderError || window.document.errorText

                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 12 }
                height: errorRow.implicitHeight + 16
                visible: message.length > 0
                radius: 6
                color: "#fbe9e7"
                border.color: "#c0392b"

                RowLayout {
                    id: errorRow
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 12 }
                    spacing: 12

                    Text {
                        text: parent.parent.message
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        color: "#8e2a1e"
                        font.pixelSize: 15
                        Layout.fillWidth: true
                    }
                    Button {
                        text: "关闭"
                        // 不能绘制时没有可恢复的操作，提示一直保留
                        visible: viewport.renderError.length === 0
                        Layout.minimumHeight: window.touchTargetSize
                        Layout.minimumWidth: 64
                        onClicked: window.document.clearError()
                    }
                }
            }
        }
    }
}
