// 导出加工区之前的核对：选哪几个、导出到哪里。有同名的文件夹时再问一次
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import StepViewer

AppDialog {
    id: dialog

    required property MachiningZones machining
    property var checkedIds: [] // 按加工区的先后
    property string folder // 本机路径，正斜杠；空字符串表示还没有选
    readonly property bool canExport: checkedIds.length > 0 && folder.length > 0
    readonly property var plan: visible && canExport ? machining.planExport(checkedIds, fileUrl(folder)) : []
    readonly property var assemblyParts: visible ? machining.assemblyPartsIn(checkedIds) : null
    signal confirmed(var zoneIds, url folder)

    // zoneId 为 0 时勾选全部非空的加工区
    function show(zoneId) {
        checkedIds = machining.zones.filter(zone => zone.kindCount > 0 && (zoneId === 0 || zone.zoneId === zoneId))
                                    .map(zone => zone.zoneId)
        folder = AppSettings.exportDirectory
        open()
    }

    function toggle(zoneId) {
        checkedIds = machining.zones.map(zone => zone.zoneId)
                                    .filter(id => checkedIds.includes(id) !== (id === zoneId))
    }

    // 路径和 file: 地址互相转换。路径里可能有 # 和 %，要转义；网络位置的路径以 // 开头
    function fileUrl(path) {
        const escaped = path.split("/").map(encodeURIComponent).join("/").replace(/%3A/g, ":")
        return (path.startsWith("/") ? "file://" : "file:///") + escaped
    }
    function localPath(url) {
        const path = decodeURIComponent(url.toString()).slice("file:".length)
        return path.startsWith("///") ? path.slice(/^\/\/\/[A-Za-z]:/.test(path) ? 3 : 2) : path
    }

    function quoted(names) {
        return names.map(name => `“${name}”`)
    }

    function planText() {
        if (checkedIds.length === 0)
            return "勾选要导出的加工区。"
        if (folder.length === 0)
            return "会在选定的位置给每个加工区新建一个文件夹，放进 STEP 文件和一张 BOM 表。"
        const names = quoted(plan.map(item => item.folderName))
        if (names.length === 1)
            return `会在这里新建 1 个文件夹：${names[0]}，放进它的 STEP 文件和一张 BOM 表。`
        const list = names.length > 3 ? `${names.slice(0, 2).join("")}等`
                                      : `${names.slice(0, -1).join("")}和${names[names.length - 1]}`
        return `会在这里新建 ${names.length} 个文件夹：${list}，各放进自己的 STEP 文件和一张 BOM 表。`
    }

    // 没有来自装配体的零件时为空
    function assemblyText() {
        if (!assemblyParts || assemblyParts.partCount === 0)
            return ""
        const names = assemblyParts.assemblyNames
        const [source, target] = names.length === 1 ? [`装配体“${names[0]}”`, "它"] : [` ${names.length} 个装配体`, "它们"]
        return `有 ${assemblyParts.partCount} 种零件来自${source}，导出时要把${target}重新读一遍，大文件约 1 分钟。`
    }

    title: "导出加工区"
    closable: true
    width: Theme.machiningDialogWidth

    onAccepted: {
        if (!canExport)
            return
        const start = () => {
            close()
            confirmed(checkedIds, fileUrl(folder))
        }
        // 重新看一次：对话框开着时，那个位置的内容可能变了
        const taken = machining.planExport(checkedIds, fileUrl(folder)).filter(item => item.nameTaken)
        if (taken.length === 0) {
            start()
        } else if (taken.length === 1) {
            nameDialog.ask(`“${taken[0].name}”已经存在`,
                           `${Theme.nativePath(folder)} 里已经有一个叫“${taken[0].name}”的文件夹。应用不会改动或删除它。`,
                           `存到“${taken[0].folderName}”`, false, start)
        } else {
            nameDialog.ask(`有 ${taken.length} 个文件夹已经存在`,
                           `${Theme.nativePath(folder)} 里已经有同名的文件夹。应用不会改动或删除它们，这次改用别的名称：\n`
                           + taken.map(item => `${item.name} → ${item.folderName}`).join("\n"),
                           "改名后导出", false, start)
        }
    }

    Item {
        width: parent.width
        height: Theme.dialogInputGap + frame.height

        Rectangle {
            id: frame
            anchors.bottom: parent.bottom
            width: parent.width
            height: list.height + 2 * Theme.lineWidth
            radius: Theme.radiusGroup
            color: "transparent"
            border.width: Theme.lineWidth
            border.color: Theme.border

            Flickable {
                id: list
                x: Theme.lineWidth
                y: Theme.lineWidth
                width: parent.width - 2 * Theme.lineWidth
                height: Math.min(contentHeight, Theme.pickerMaxHeight)
                contentHeight: rows.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                acceptedButtons: Qt.NoButton
                ScrollBar.vertical: ScrollThumb {}

                Column {
                    id: rows
                    width: parent.width

                    Repeater {
                        model: dialog.machining.zones

                        delegate: Item {
                            id: zoneRow

                            required property var modelData
                            required property int index
                            readonly property bool checkable: modelData.kindCount > 0
                            readonly property bool checked: dialog.checkedIds.includes(modelData.zoneId)

                            width: rows.width
                            height: Theme.exportRowHeight
                            activeFocusOnTab: checkable
                            Keys.onSpacePressed: dialog.toggle(modelData.zoneId)

                            Rectangle {
                                visible: zoneRow.index > 0
                                width: parent.width
                                height: Theme.lineWidth
                                color: Theme.border
                            }
                            MouseArea {
                                anchors.fill: parent
                                enabled: zoneRow.checkable
                                onClicked: dialog.toggle(zoneRow.modelData.zoneId)
                            }
                            Rectangle {
                                id: tick
                                anchors {
                                    left: parent.left
                                    leftMargin: Theme.space10
                                    verticalCenter: parent.verticalCenter
                                }
                                width: Theme.tickSize
                                height: width
                                radius: Theme.radiusSmall
                                color: zoneRow.checked ? Theme.accent : zoneRow.checkable ? Theme.surface : Theme.surface2
                                border.width: Theme.tickBorder
                                border.color: zoneRow.activeFocus ? Theme.text : zoneRow.checked ? Theme.accent
                                              : zoneRow.checkable ? Theme.borderStrong : Theme.border

                                AppIcon {
                                    anchors.centerIn: parent
                                    visible: zoneRow.checked
                                    name: "check"
                                    size: Theme.iconSmall
                                    color: Theme.accentText
                                }
                            }
                            AppText {
                                id: nameText
                                anchors {
                                    left: tick.right
                                    leftMargin: Theme.space10
                                    verticalCenter: parent.verticalCenter
                                }
                                width: Theme.exportNameWidth
                                text: zoneRow.modelData.name
                                elide: Text.ElideRight
                                color: zoneRow.checkable ? Theme.text : Theme.text3
                                font.weight: Font.DemiBold
                            }
                            AppText {
                                anchors {
                                    left: nameText.right
                                    leftMargin: Theme.space10
                                    right: countText.left
                                    rightMargin: Theme.space10
                                    verticalCenter: parent.verticalCenter
                                }
                                text: [zoneRow.modelData.process, zoneRow.modelData.material]
                                          .filter(name => name.length > 0).join(" · ")
                                elide: Text.ElideRight
                                color: zoneRow.checkable ? Theme.text2 : Theme.text3
                            }
                            AppText {
                                id: countText
                                anchors {
                                    right: parent.right
                                    rightMargin: Theme.space14
                                    verticalCenter: parent.verticalCenter
                                }
                                text: zoneRow.checkable
                                      ? `${zoneRow.modelData.kindCount} 种 · ${zoneRow.modelData.pieceCount} 件`
                                      : "空的，不导出"
                                color: zoneRow.checkable ? Theme.text2 : Theme.text3
                            }
                        }
                    }
                }
            }
        }
    }

    Item {
        width: parent.width
        height: Theme.space16 + Theme.controlHeight

        AppText {
            anchors { left: parent.left; verticalCenter: folderBox.verticalCenter }
            text: "导出到"
            color: Theme.text2
        }
        Rectangle {
            id: folderBox
            anchors {
                left: parent.left
                leftMargin: Theme.settingsLabelWidth + Theme.space10
                right: folderButton.left
                rightMargin: Theme.space10
                bottom: parent.bottom
            }
            height: Theme.controlHeight
            radius: Theme.radiusControl
            color: Theme.surface2
            border.width: Theme.lineWidth
            border.color: Theme.border

            AppText {
                readonly property bool chosen: dialog.folder.length > 0

                anchors { fill: parent; leftMargin: Theme.space10; rightMargin: Theme.space10 }
                text: chosen ? Theme.nativePath(dialog.folder) : "还没有选位置"
                elide: Text.ElideMiddle
                color: chosen ? Theme.text : Theme.text3
                font.family: chosen ? Theme.monoFont : Application.font.family
                font.pixelSize: Theme.fontSmall
            }
        }
        ActionButton {
            id: folderButton
            anchors { right: parent.right; bottom: parent.bottom }
            text: dialog.folder.length > 0 ? "更改…" : "选择…"
            onClicked: {
                if (dialog.folder.length > 0)
                    folderDialog.currentFolder = dialog.fileUrl(dialog.folder)
                folderDialog.open()
            }
        }
    }
    AppText {
        width: parent.width
        leftPadding: Theme.settingsLabelWidth + Theme.space10
        topPadding: Theme.space6
        wrapMode: Text.Wrap
        text: dialog.planText()
        color: Theme.text3
        font.pixelSize: Theme.fontSmall
    }
    AppText {
        width: parent.width
        leftPadding: Theme.settingsLabelWidth + Theme.space10
        topPadding: Theme.space6
        visible: text.length > 0
        wrapMode: Text.Wrap
        text: dialog.assemblyText()
        color: Theme.text3
        font.pixelSize: Theme.fontSmall
    }

    FolderDialog {
        id: folderDialog
        title: "选择导出到哪个文件夹"
        onAccepted: dialog.folder = dialog.localPath(selectedFolder)
    }
    ConfirmDialog { id: nameDialog }

    footerData: [
        DialogButton {
            text: "取消"
            onClicked: dialog.close()
        },
        DialogButton {
            text: "导出"
            iconName: "export"
            kind: "primary"
            enabled: dialog.canExport
            onClicked: dialog.accept()
        }
    ]
}
