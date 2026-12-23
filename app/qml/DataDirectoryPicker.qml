// 更改数据目录和恢复默认位置，都要先确认；改动在重启后生效
import QtQuick
import QtQuick.Dialogs
import StepViewer

Item {
    id: root

    readonly property bool busy: confirm.visible

    function change() {
        folderDialog.open()
    }

    function restore() {
        confirm.ask("恢复默认的数据目录？", "重启后生效，原目录里的内容不会移动或删除。", "恢复默认", false,
                    () => AppSettings.nextDataDirectory = "")
    }

    FolderDialog {
        id: folderDialog
        title: "选择数据目录"
        onAccepted: {
            const folder = selectedFolder.toString()
            confirm.ask("更改数据目录？",
                        `新目录：${Theme.nativePath(decodeURIComponent(folder.replace(/^file:\/{2,3}/, "")))}\n`
                        + "重启后生效，原目录里的内容不会移动或删除。",
                        "更改", false, () => AppSettings.nextDataDirectory = folder)
        }
    }

    ConfirmDialog { id: confirm }
}
