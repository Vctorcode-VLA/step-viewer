// 加工区用到的弹窗：新建和修改加工区、工艺和材料的清单、导出的核对、进度和结果。
// 整个窗口只放一份，两个页面的加工区一栏和文件库的右键菜单都从这里打开
import QtCore
import QtQuick
import QtQuick.Dialogs
import StepViewer

Item {
    id: dialogs

    required property MachiningZones machining
    required property FileLibrary library
    property var exportedFileIds: [] // 正在给它们选导出的位置
    readonly property bool dialogOpen: zoneDialog.visible || optionsDialog.visible || exportDialog.visible
                                       || exportProgress.visible || resultDialog.visible

    // 新建加工区；fileIds 不为空时，建好后把这些文件放进去
    function newZone(fileIds) {
        zoneDialog.create(fileIds.length > 0 ? zoneId => machining.addFiles(zoneId, fileIds) : null)
    }
    // 新建加工区，建好后调用 callback(zoneId)
    function newZoneThen(callback) {
        zoneDialog.create(callback)
    }
    function editZone(zoneId) {
        zoneDialog.edit(zoneId)
    }
    function manageOptions() {
        optionsDialog.show()
    }
    // 打开导出的核对；zoneId 不为 0 时只勾选这一个加工区
    function exportZones(zoneId) {
        exportDialog.show(zoneId)
    }
    // 文件库里文件的“导出 STEP…”
    function exportFiles(fileIds) {
        if (fileIds.length === 0)
            return
        exportedFileIds = fileIds.slice()
        const folder = AppSettings.exportDirectory.length > 0
                     ? exportDialog.fileUrl(AppSettings.exportDirectory)
                     : StandardPaths.writableLocation(StandardPaths.DocumentsLocation).toString()
        if (fileIds.length === 1) {
            saveDialog.currentFolder = folder
            const name = library.fileName(fileIds[0])
            saveDialog.defaultSuffix = name.includes(".") ? name.slice(name.lastIndexOf(".") + 1) : "step" // 手打的名字不带扩展名时补上
            saveDialog.selectedFile = `${folder}/${encodeURIComponent(name)}`
            saveDialog.open()
        } else {
            folderDialog.currentFolder = folder
            folderDialog.open()
        }
    }

    // begin 开始一次导出。没能开始时不会有 exportFinished，在这里说明原因
    function startExport(begin) {
        machining.clearError()
        begin()
        if (!machining.exporting && machining.errorText.length > 0) {
            resultDialog.showFailure(machining.errorText)
            machining.clearError()
        }
    }

    Connections {
        target: dialogs.machining
        function onExportFinished(result) {
            if (!result.cancelled)
                resultDialog.show(result)
        }
    }

    MachiningZoneDialog {
        id: zoneDialog
        machining: dialogs.machining
        onManageRequested: dialogs.manageOptions()
    }
    // 要能叠在新建加工区的对话框上面，声明在它后面
    MachiningOptionsDialog {
        id: optionsDialog
        machining: dialogs.machining
    }
    MachiningExportDialog {
        id: exportDialog
        machining: dialogs.machining
        onConfirmed: (zoneIds, folder) => dialogs.startExport(() => dialogs.machining.startExport(zoneIds, folder))
    }
    MachiningExportProgress {
        id: exportProgress
        machining: dialogs.machining
    }
    MachiningResultDialog {
        id: resultDialog
        machining: dialogs.machining
    }

    FileDialog {
        id: saveDialog
        title: "导出 STEP"
        fileMode: FileDialog.SaveFile
        nameFilters: ["STEP 文件 (*.step *.stp)", "所有文件 (*)"]
        onAccepted: dialogs.startExport(() => dialogs.machining.exportFiles(dialogs.exportedFileIds, selectedFile))
    }
    FolderDialog {
        id: folderDialog
        title: "选择导出到哪个文件夹"
        onAccepted: dialogs.startExport(() => dialogs.machining.exportFiles(dialogs.exportedFileIds, selectedFolder))
    }
}
