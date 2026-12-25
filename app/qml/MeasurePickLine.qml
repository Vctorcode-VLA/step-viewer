// 测量所选对象的一行：序号、类型、零件名。属性与 MeasureTool.picks 的角色同名
import QtQuick
import StepViewer

Item {
    id: root

    required property int number
    required property string kindName
    required property string partName

    implicitHeight: Theme.measureRowHeight

    Rectangle {
        id: numberDot
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.badgeSize
        height: width
        radius: width / 2
        color: Theme.accent

        AppText {
            anchors.centerIn: parent
            text: root.number
            color: Theme.accentText
            font.pixelSize: Theme.fontTiny
            font.weight: Font.DemiBold
        }
    }
    AppText {
        id: kindText
        anchors { left: numberDot.right; leftMargin: Theme.space8; verticalCenter: parent.verticalCenter }
        text: root.kindName
        font.weight: Font.DemiBold
    }
    AppText {
        anchors {
            left: kindText.right
            leftMargin: Theme.space8
            right: parent.right
            verticalCenter: parent.verticalCenter
        }
        text: root.partName
        color: Theme.text2
        elide: Text.ElideRight
    }
}
