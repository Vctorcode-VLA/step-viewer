// 检查触摸手势：点一下、拖动、双指和长按互不混淆，开始拖动和手指增减时画面不跳。不依赖 Qt。
#include <cmath>
#include <cstdio>
#include <vector>

#include "app/touch_gesture.h"

namespace {

using Press = TouchStep::Press;

constexpr double kDragThreshold = 10.0;

bool Expect(bool condition, const char* message)
{
    if (!condition) {
        std::printf("错误：%s\n", message);
    }
    return condition;
}

bool IsNear(double a, double b)
{
    return std::abs(a - b) < 1e-9;
}

TouchStep Update(TouchGesture& gesture, const std::vector<TouchPoint>& points)
{
    return gesture.update(points, kDragThreshold);
}

bool HasRotation(const TouchStep& step)
{
    return step.rotateX != 0.0 || step.rotateY != 0.0;
}

bool HasPanOrZoom(const TouchStep& step)
{
    return step.panX != 0.0 || step.panY != 0.0 || step.zoomFactor != 1.0;
}

bool IsEmpty(const TouchStep& step)
{
    return step.press == Press::None && !HasRotation(step) && !HasPanOrZoom(step);
}

bool IsPressAt(const TouchStep& step, Press press, double x, double y)
{
    return step.press == press && step.pressX == x && step.pressY == y && !HasRotation(step)
        && !HasPanOrZoom(step);
}

bool TapsDespiteJitter()
{
    TouchGesture gesture;
    return Expect(IsPressAt(Update(gesture, {{1, 100, 100}}), Press::Began, 100, 100), "按下时没有开始按压")
        && Expect(IsEmpty(Update(gesture, {{1, 106, 108}})), "没有超过阈值的抖动产生了动作") // 恰好是阈值
        && Expect(IsPressAt(Update(gesture, {}), Press::Tapped, 100, 100), "轻微抖动后抬起没有算点一下");
}

bool RotatesWithoutJump()
{
    TouchGesture gesture;
    Update(gesture, {{1, 100, 100}});
    const TouchStep crossing = Update(gesture, {{1, 120, 100}});
    if (!Expect(crossing.press == Press::Ended && !HasRotation(crossing), "越过阈值的那一次不应旋转")) {
        return false;
    }
    const TouchStep first = Update(gesture, {{1, 123, 98}});
    const TouchStep second = Update(gesture, {{1, 100, 100}}); // 回到按下的位置也仍是拖动
    return Expect(first.press == Press::None && second.press == Press::None, "拖动时按压结束报告了不止一次")
        && Expect(first.rotateX == 3 && first.rotateY == -2 && second.rotateX == -23 && second.rotateY == 2,
                  "旋转量不是与上一次的位置差")
        && Expect(IsEmpty(Update(gesture, {})), "拖动后抬起算成了点一下");
}

bool SecondFingerEndsPress()
{
    TouchGesture gesture;
    Update(gesture, {{1, 100, 100}});
    const TouchStep added = Update(gesture, {{1, 100, 100}, {2, 200, 100}});
    return Expect(added.press == Press::Ended && !HasPanOrZoom(added), "按下第二根手指后按压没有结束，或者画面动了")
        && Expect(HasPanOrZoom(Update(gesture, {{1, 100, 100}, {2, 220, 100}})), "按下第二根手指后不能平移和缩放")
        && Expect(IsEmpty(Update(gesture, {})), "双指操作后全部抬起算成了点一下");
}

bool RemainingFingerDoesNothing()
{
    TouchGesture gesture;
    Update(gesture, {{1, 100, 100}, {2, 200, 100}});
    return Expect(IsEmpty(Update(gesture, {{2, 200, 100}})) && IsEmpty(Update(gesture, {{2, 260, 100}})),
                  "双指后剩下的一根手指产生了动作")
        && Expect(IsEmpty(Update(gesture, {})), "双指后逐根抬起算成了点一下")
        && Expect(IsPressAt(Update(gesture, {{3, 50, 60}}), Press::Began, 50, 60), "全部抬起后再按不是新的按压");
}

bool PansAndZooms()
{
    TouchGesture gesture;
    Update(gesture, {{1, 100, 100}, {2, 200, 100}});
    const TouchStep moved = Update(gesture, {{1, 100, 120}, {2, 250, 120}});
    if (!Expect(moved.panX == 25 && moved.panY == 20, "双指的平移量不对")
        || !Expect(IsNear(moved.zoomFactor, 1.5) && moved.zoomX == 175 && moved.zoomY == 120,
                   "双指的缩放比例或中心不对")) {
        return false;
    }
    const TouchStep together = Update(gesture, {{1, 175, 120}, {2, 176, 120}}); // 距离是 1
    const TouchStep apart = Update(gesture, {{1, 100, 120}, {2, 200, 120}});
    if (!Expect(together.zoomFactor == 1.0 && apart.zoomFactor == 1.0, "两指重合时不应缩放")) {
        return false;
    }
    return Expect(IsEmpty(Update(gesture, {{1, 100, 120}, {3, 400, 300}})), "双指中换了一根手指时画面跳了");
}

bool LongPressSwallowsRest()
{
    TouchGesture gesture;
    if (!Expect(!gesture.longPress(), "没有按下时不应有长按")) {
        return false;
    }
    Update(gesture, {{1, 100, 100}});
    if (!Expect(gesture.longPress(), "按压中的长按没有被接受")
        || !Expect(IsEmpty(Update(gesture, {{1, 150, 100}})), "长按后移动产生了动作")
        || !Expect(IsEmpty(Update(gesture, {{1, 150, 100}, {2, 200, 100}}))
                       && IsEmpty(Update(gesture, {{1, 150, 100}, {2, 300, 150}})),
                   "长按后按下第二根手指产生了动作")
        || !Expect(IsEmpty(Update(gesture, {})), "长按后抬起算成了点一下")) {
        return false;
    }
    Update(gesture, {{1, 100, 100}});
    Update(gesture, {{1, 150, 100}});
    if (!Expect(!gesture.longPress(), "旋转中不应有长按")) {
        return false;
    }
    Update(gesture, {{1, 150, 100}, {2, 200, 100}});
    return Expect(!gesture.longPress(), "双指中不应有长按");
}

bool ReplacedFingerDoesNothing()
{
    TouchGesture gesture;
    Update(gesture, {{1, 100, 100}});
    return Expect(Update(gesture, {{2, 101, 100}}).press == Press::Ended, "换成另一根手指后按压没有结束")
        && Expect(IsEmpty(Update(gesture, {{2, 180, 100}})), "换成另一根手指后移动产生了动作")
        && Expect(IsEmpty(Update(gesture, {})), "换成另一根手指后抬起算成了点一下");
}

bool CancelsPress()
{
    TouchGesture gesture;
    Update(gesture, {{1, 100, 100}});
    return Expect(gesture.cancel().press == Press::Ended, "取消时按压没有结束")
        && Expect(IsPressAt(Update(gesture, {{1, 30, 40}}), Press::Began, 30, 40), "取消后再按不是新的按压");
}

} // namespace

int main()
{
    const bool isPassed = TapsDespiteJitter() && RotatesWithoutJump() && SecondFingerEndsPress()
        && RemainingFingerDoesNothing() && PansAndZooms() && LongPressSwallowsRest()
        && ReplacedFingerDoesNothing() && CancelsPress();
    std::puts(isPassed ? "通过" : "未通过");
    return isPassed ? 0 : 1;
}
