// 检查装配树的状态：子装配的隐藏和选中作用于它下面的全部实例，退出孤立后恰好恢复，撤回和重做能完整恢复隐藏、透明和孤立。不依赖 Qt。
#include <cstdint>
#include <cstdio>
#include <memory>
#include <utility>
#include <vector>

#include "app/assembly_state.h"

namespace {

using Flags = std::vector<std::uint8_t>;

constexpr std::uint8_t kHidden = InstanceHidden;
constexpr std::uint8_t kSelected = InstanceSelected;
constexpr std::uint8_t kTransparent = InstanceTransparent;

// 节点序号。零件 0 的实例依次在外层组件、内层组件和根下，零件 1 的在内层组件和根下，
// 所以 flags 的顺序（kBolt1、kBolt2、kBolt3、kPlate1、kPlate2）与节点的先序不同
enum Node { kRoot, kOuter, kBolt1, kInner, kPlate1, kBolt2, kPlate2, kBolt3 };

std::shared_ptr<const LoadedModel> MakeModel()
{
    LoadedModel model;
    model.parts.resize(2);
    model.parts[0].instances.resize(3);
    model.parts[1].instances.resize(2);
    model.nodes = {
        {"根", -1, -1, -1, 1},        {"外层组件", kRoot, -1, -1, 1}, {"螺栓", kOuter, 0, 0, 1},
        {"内层组件", kOuter, -1, -1, 1}, {"板", kInner, 1, 0, 1},       {"螺栓", kInner, 0, 1, 1},
        {"板", kRoot, 1, 1, 1},       {"螺栓", kRoot, 0, 2, 1},
    };
    return std::make_shared<const LoadedModel>(std::move(model));
}

bool Expect(bool condition, const char* message)
{
    if (!condition) {
        std::printf("错误：%s\n", message);
    }
    return condition;
}

bool HidesSubassembly()
{
    AssemblyState state;
    state.setModel(MakeModel());
    state.setHidden(kInner, true);
    return Expect(state.flags() == Flags{0, kHidden, 0, kHidden, 0}, "隐藏子装配后的显示状态不对")
        && Expect(state.hiddenCount() == 2, "隐藏子装配后的隐藏计数不对")
        && Expect(state.isHidden(kInner) && !state.isHidden(kOuter) && !state.isHidden(kRoot),
                  "下面的实例全部隐藏时，也只有这时，子装配才显示为已隐藏");
}

bool SelectsSubassembly()
{
    AssemblyState state;
    state.setModel(MakeModel());
    state.select(kPlate1, false);
    state.select(kPlate2, true);
    state.select(kOuter, true); // 加进上级时去掉它的下级
    const Flags expected = {kSelected, kSelected, 0, kSelected, kSelected};
    if (!Expect(state.flags() == expected && state.isSelected(kPlate1), "选中子装配后，算选中的实例不对")
        || !Expect(!state.isInSelection(kPlate1), "加选上级后，下级还在选中集合里")) {
        return false;
    }
    state.select(kPlate1, true); // 上级在集合里，不变
    if (!Expect(state.flags() == expected && !state.isInSelection(kPlate1), "上级已选中时加选下级不应有变化")) {
        return false;
    }
    state.select(kOuter, true); // 再点一次去掉
    return Expect(state.flags() == Flags{0, 0, 0, 0, kSelected}, "去掉子装配后，算选中的实例不对");
}

bool ReportsOnlySelectedNode()
{
    AssemblyState state;
    state.setModel(MakeModel());
    if (!Expect(state.onlySelectedNode() == -1, "没有选中时不应有唯一选中的节点")) {
        return false;
    }
    state.select(kPlate1, false);
    if (!Expect(state.onlySelectedNode() == kPlate1, "选了一个零件时，唯一选中的节点不对")) {
        return false;
    }
    state.select(kPlate2, true);
    if (!Expect(state.onlySelectedNode() == -1, "选了多个节点时不应有唯一选中的节点")) {
        return false;
    }
    state.select(kInner, false); // 下面有两个算选中的实例，但集合里只有它自己
    return Expect(state.onlySelectedNode() == kInner, "选了一个子装配时，唯一选中的节点不对");
}

bool RestoresAfterIsolate()
{
    AssemblyState state;
    state.setModel(MakeModel());
    state.setHidden(kBolt3, true);
    state.select(kInner, false);
    state.isolateSelection();
    if (!Expect(state.flags() == Flags{kHidden, 0, kHidden, 0, kHidden}, "孤立后的显示状态不对")
        || !Expect(state.isolateLabel() == "内层组件", "孤立一个节点时的名称不对")) {
        return false;
    }
    state.setHidden(kPlate1, true);
    state.select(kBolt3, false); // 原先隐藏的也能孤立出来
    state.select(kBolt1, true);
    state.isolateSelection();
    if (!Expect(state.flags() == Flags{0, kHidden, 0, kHidden, kHidden}, "孤立中再次孤立后的显示状态不对")
        || !Expect(state.isolateLabel() == "2 个零件", "孤立多个节点时的名称不对")) {
        return false;
    }
    state.exitIsolate();
    return Expect(!state.isIsolating() && state.flags() == Flags{0, 0, kHidden, 0, 0},
                  "退出孤立后没有恢复到孤立之前");
}

bool UndoesAndRedoes()
{
    const Flags allShown = {0, 0, 0, 0, 0};
    const Flags onlyBolt3Hidden = {0, 0, kHidden, 0, 0};
    AssemblyState state;
    state.setModel(MakeModel());
    state.setHidden(kBolt3, true);
    state.undo();
    if (!Expect(state.flags() == allShown && state.hiddenCount() == 0, "撤回隐藏后没有恢复原样")) {
        return false;
    }
    state.redo();
    if (!Expect(state.flags() == onlyBolt3Hidden && state.hiddenCount() == 1 && !state.canRedo(),
                "重做后没有重新隐藏")) {
        return false;
    }
    state.select(kInner, false);
    state.isolateSelection();
    const Flags isolated = state.flags();
    state.exitIsolate();
    state.undo();
    if (!Expect(state.isIsolating() && state.isolateLabel() == "内层组件" && state.flags() == isolated,
                "撤回“退出孤立”后没有回到孤立中")) {
        return false;
    }
    state.exitIsolate();
    if (!Expect(!state.isIsolating() && state.flags() == onlyBolt3Hidden,
                "撤回回到孤立后再退出，没有恢复到孤立之前")) {
        return false;
    }
    while (state.canUndo()) {
        state.undo();
    }
    if (!Expect(!state.isIsolating() && state.isolateLabel().empty() && state.flags() == allShown,
                "连续撤回到头后没有全部显示")) {
        return false;
    }
    state.showAll(); // 没有变化
    if (!Expect(!state.canUndo() && state.canRedo(), "没有改变显示的操作记了步骤或清掉了重做记录")) {
        return false;
    }
    state.setHidden(kPlate1, true);
    if (!Expect(!state.canRedo(), "撤回后做了新的隐藏，重做记录没有清空")) {
        return false;
    }
    state.setHidden(kPlate1, true); // 已经隐藏
    state.undo();
    if (!Expect(!state.canUndo(), "对已隐藏的零件再隐藏增加了步骤")) {
        return false;
    }
    state.redo();
    state.setHidden(kPlate2, true);
    state.undo(); // 此时撤回和重做都有记录
    state.setModel(MakeModel());
    if (!Expect(!state.canUndo() && !state.canRedo(), "换模型后撤回或重做记录没有清空")) {
        return false;
    }
    for (int i = 0; i <= 100; ++i) { // 101 步，超出上限的是最早的一步
        state.setHidden(kBolt1, i % 2 == 0);
    }
    int steps = 0;
    for (; state.canUndo(); ++steps) {
        state.undo();
    }
    const Flags afterFirstStep = {kHidden, 0, 0, 0, 0};
    return Expect(steps == 100 && state.flags() == afterFirstStep, "超出 100 步时丢掉的不是最早的一步");
}

bool MakesSubassemblyTransparent()
{
    AssemblyState state;
    state.setModel(MakeModel());
    state.setHidden(kPlate1, true);
    state.select(kInner, false);
    state.setSelectionTransparent(true);
    constexpr std::uint8_t both = kSelected | kTransparent;
    if (!Expect(state.flags() == Flags{0, both, 0, both | kHidden, 0}, "子装配设透明后的显示状态不对")
        || !Expect(state.hiddenCount() == 1, "设透明改了隐藏计数")) {
        return false;
    }
    state.setSelectionTransparent(false);
    return Expect(state.flags() == Flags{0, kSelected, 0, kSelected | kHidden, 0}, "取消透明后没有恢复");
}

bool UndoesAndRedoesTransparent()
{
    const Flags allOpaque = {0, 0, 0, 0, 0};
    const Flags bolt3Transparent = {0, 0, kTransparent, 0, 0};
    AssemblyState state;
    state.setModel(MakeModel());
    state.select(kBolt3, false);
    state.setSelectionTransparent(true);
    state.setSelectionTransparent(true); // 已经透明，不记步骤
    state.clearSelection();
    state.undo();
    if (!Expect(state.flags() == allOpaque, "撤回设透明后没有恢复原样")
        || !Expect(!state.canUndo(), "对已透明的零件再设透明增加了步骤")) {
        return false;
    }
    state.redo();
    if (!Expect(state.flags() == bolt3Transparent, "重做后没有重新透明")) {
        return false;
    }
    state.showAll();
    return Expect(state.flags() == bolt3Transparent, "“显示全部”清掉了透明");
}

} // namespace

int main()
{
    const bool isPassed = HidesSubassembly() && SelectsSubassembly() && ReportsOnlySelectedNode()
        && RestoresAfterIsolate() && UndoesAndRedoes() && MakesSubassemblyTransparent()
        && UndoesAndRedoesTransparent();
    std::puts(isPassed ? "通过" : "未通过");
    return isPassed ? 0 : 1;
}
