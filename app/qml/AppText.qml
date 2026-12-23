// 界面里的文字。文件名、文件夹名会显示在这里，一律按纯文本处理
import QtQuick
import StepViewer

Text {
    color: Theme.text
    font.pixelSize: Theme.fontBody
    textFormat: Text.PlainText
    verticalAlignment: Text.AlignVCenter
}
