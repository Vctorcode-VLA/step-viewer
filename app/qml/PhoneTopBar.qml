// 手机页面的顶栏：返回按钮（可以没有）、标题和第二行、右边放使用者给的内容，底部一条分隔线。
// 高度由使用者给。右边的内容排成一行，各自用 anchors.verticalCenter 或占满 parent.height
import QtQuick
import StepViewer

Item {
    id: root

    property bool backShown: true
    property bool backEnabled: true
    property string title
    property string subtitle // 空字符串时标题单独居中
    property bool largeTitle: false // 页面标题用大号，文件名和文件夹名用小号
    default property alias actions: actionRow.data
    signal backRequested()

    Item {
        id: content
        anchors.fill: parent
        anchors.bottomMargin: Theme.lineWidth

        IconButton {
            id: backButton
            anchors { left: parent.left; leftMargin: Theme.topBarPadding; verticalCenter: parent.verticalCenter }
            visible: root.backShown
            enabled: root.backEnabled
            iconName: "back"
            tip: "返回"
            onClicked: root.backRequested()
        }

        Column {
            anchors {
                left: root.backShown ? backButton.right : parent.left
                leftMargin: root.backShown ? 0 : Theme.topBarPadding + Theme.topBarTitleIndent
                right: actionRow.left
                verticalCenter: parent.verticalCenter
            }

            AppText {
                width: parent.width
                height: root.largeTitle ? Theme.pageTitleLine : Theme.barTitleLine
                text: root.title
                elide: Text.ElideMiddle
                font.pixelSize: root.largeTitle ? Theme.fontPageTitle : Theme.fontBarTitle
                font.weight: Font.DemiBold
            }
            AppText {
                width: parent.width
                height: Theme.barSubtitleLine
                visible: root.subtitle.length > 0
                text: root.subtitle
                elide: Text.ElideRight
                color: Theme.text3
                font.pixelSize: Theme.fontCaption
            }
        }

        Row {
            id: actionRow
            anchors { right: parent.right; rightMargin: Theme.topBarPadding }
            height: parent.height
        }
    }

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: Theme.lineWidth
        color: Theme.border
    }
}
