// 直接在卡片或列表行上改名：回车或点别处确认，Esc 取消
import QtQuick
import StepViewer

InputField {
    id: control

    property string initialText
    signal committed(string text)
    signal cancelled()

    font.weight: Font.DemiBold
    onEditingFinished: committed(text)
    Keys.onEscapePressed: cancelled()

    Component.onCompleted: {
        text = initialText
        forceActiveFocus()
        selectAll()
    }
}
