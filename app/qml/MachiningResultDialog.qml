// 导出的结果：成功时可以打开文件夹，没有导出的零件列在警告条里
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

AppDialog {
    id: dialog

    required property MachiningZones machining
    property string message
    property var warnings: []
    property string folder // 空字符串时没有可以打开的

    // result 见 MachiningZones 的 exportFinished
    function show(result) {
        if (result.error.length > 0) {
            showFailure(result.error)
            return
        }
        const forZones = result.kind === "zones"
        const count = forZones ? result.folders.length : result.stepFileCount
        const skipped = result.skippedItems.length
        if (count === 0)
            title = forZones ? "没有导出任何加工区" : "没有导出任何文件"
        else if (forZones)
            title = `已导出 ${count} 个加工区` + (skipped > 0 ? `，有 ${skipped} 种零件没有导出` : "")
        else
            title = `已导出 ${count} 个文件` + (skipped > 0 ? `，有 ${skipped} 个没有导出` : "")
        message = count === 0 ? ""
                  : forZones ? `${result.stepFileCount} 个 STEP 文件，${result.bomCount} 张 BOM 表，在 ${result.targetDir}。`
                             : `在 ${result.targetDir}。`
        warnings = result.skippedItems.map(item => `${item} 的文件找不到了`)
                         .concat(result.emptyZones.map(name => `“${name}”没有可以导出的零件，没有建文件夹`))
        folder = count === 0 ? "" : result.targetDir
        open()
    }

    function showFailure(reason) {
        title = "导出失败"
        message = reason
        warnings = []
        folder = ""
        open()
    }

    onAccepted: close()

    Item {
        width: parent.width
        height: Theme.space12 + list.height
        visible: dialog.warnings.length > 0

        Flickable {
            id: list
            anchors.bottom: parent.bottom
            width: parent.width
            height: Math.min(contentHeight, Theme.pickerMaxHeight)
            contentHeight: banner.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            acceptedButtons: Qt.NoButton
            ScrollBar.vertical: ScrollThumb {}

            MessageBanner {
                id: banner
                width: parent.width
                dismissable: false
                message: dialog.warnings.join("\n")
            }
        }
    }
    AppText {
        width: parent.width
        topPadding: Theme.space8
        visible: text.length > 0
        text: dialog.message
        color: Theme.text2
        wrapMode: Text.Wrap
    }

    footerData: [
        DialogButton {
            text: "打开文件夹"
            visible: dialog.folder.length > 0
            onClicked: {
                dialog.machining.clearError()
                dialog.machining.showInFolder(dialog.folder)
                if (dialog.machining.errorText.length > 0) {
                    dialog.message = dialog.machining.errorText
                    dialog.machining.clearError()
                } else {
                    dialog.close()
                }
            }
        },
        DialogButton {
            text: dialog.folder.length > 0 ? "完成" : "知道了"
            kind: "primary"
            onClicked: dialog.accept()
        }
    ]
}
