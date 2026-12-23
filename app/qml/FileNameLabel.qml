// 文件名：基本名放不下时省略，扩展名用弱色一直显示
import QtQuick
import StepViewer

Item {
    id: root

    property string baseName
    property string extension
    property string note // 名称后面的附加说明，空间够才显示得全
    property color color: Theme.text
    property int weight: Font.Normal

    implicitHeight: Theme.lineBody

    AppText {
        id: base
        height: parent.height
        width: Math.min(implicitWidth, root.width - ext.implicitWidth)
        text: root.baseName
        elide: Text.ElideRight
        color: root.color
        font.weight: root.weight
    }
    AppText {
        id: ext
        x: base.width
        height: parent.height
        text: root.extension
        color: Theme.text3
    }
    AppText {
        x: ext.x + ext.width + Theme.space10
        width: Math.max(0, root.width - x)
        height: parent.height
        visible: root.note.length > 0
        text: root.note
        elide: Text.ElideRight
        color: Theme.text3
        font.pixelSize: Theme.fontSmall
    }
}
