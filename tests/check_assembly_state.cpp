// 检查装配树的状态：子装配的隐藏和选中作用于它下面的全部实例，退出孤立后恰好恢复。不依赖 Qt。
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

} // namespace

int main()
{
    const bool isPassed = HidesSubassembly() && SelectsSubassembly() && RestoresAfterIsolate();
    std::puts(isPassed ? "通过" : "未通过");
    return isPassed ? 0 : 1;
}
