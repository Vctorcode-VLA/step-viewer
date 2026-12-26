// 文件库的卡片和列表行、装配树的行上的拖动：只认鼠标左键，不移动卡片或行本身，由 FileDragGhost 跟着光标
import QtQuick

DragHandler {
    target: null
    acceptedButtons: Qt.LeftButton
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad // 触摸屏上的拖动留给列表滚动
}
