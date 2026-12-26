// 文件库页选中的文件。每次修改都给 ids 赋一个新数组，绑定才会更新
import QtQml

QtObject {
    id: selection

    property var ids: []
    readonly property int count: ids.length
    readonly property int singleId: count === 1 ? ids[0] : 0 // 恰好选中一个时是它
    property int anchorId: 0 // 按住 Shift 选一段的起点

    function contains(id) {
        return ids.includes(id)
    }

    function clear() {
        ids = []
        anchorId = 0
    }

    function selectOnly(id) {
        ids = [id]
        anchorId = id
    }

    // 加选或取消
    function toggle(id) {
        ids = contains(id) ? ids.filter(other => other !== id) : ids.concat([id])
        anchorId = id
    }

    // 选中改成 orderedIds 里从锚点到 id 的一段，含两端；锚点不变
    function selectRange(id, orderedIds) {
        const from = anchorId === 0 ? -1 : orderedIds.indexOf(anchorId)
        const to = orderedIds.indexOf(id)
        if (from < 0 || to < 0) {
            selectOnly(id)
            return
        }
        ids = orderedIds.slice(Math.min(from, to), Math.max(from, to) + 1)
    }

    function click(id, modifiers, orderedIds) {
        if (modifiers & Qt.ShiftModifier)
            selectRange(id, orderedIds)
        else if (modifiers & Qt.ControlModifier)
            toggle(id)
        else
            selectOnly(id)
    }

    // 去掉不在列表里的
    function keepOnly(listedIds) {
        ids = ids.filter(id => listedIds.indexOf(id) >= 0)
        if (listedIds.indexOf(anchorId) < 0)
            anchorId = 0
    }
}
