// 触摸手势：从一次次触摸更新里分辨点一下、长按、单指拖动和双指操作。只用标准库，不含 Qt。
// 它只管“这一串触摸是什么”，不管要对模型做什么；长按的计时也由使用它的一方负责。
#pragma once

#include <array>
#include <vector>

struct TouchPoint { // 仍按着的一根手指
    int id = -1;
    double x = 0.0;
    double y = 0.0;
};

struct TouchStep { // 一次更新的结果
    enum class Press {
        None,
        Began,  // 一次可能是点一下或长按的按压开始了
        Ended,  // 它不再可能是点一下：拖动了、多了一根手指、被取消
        Tapped, // 抬起，算点一下
    };
    Press press = Press::None;
    double pressX = 0.0; // Began、Tapped 时是按下的位置
    double pressY = 0.0;
    double rotateX = 0.0; // 单指拖动的位移
    double rotateY = 0.0;
    double panX = 0.0; // 双指中点的位移
    double panY = 0.0;
    double zoomFactor = 1.0; // 双指距离之比
    double zoomX = 0.0;      // 双指当前的中点
    double zoomY = 0.0;
};

class TouchGesture {
public:
    // points：这次事件之后仍按着的手指，只用前两根。dragThreshold：离按下的位置超过它才算拖动
    TouchStep update(const std::vector<TouchPoint>& points, double dragThreshold);
    // 确认这次按压是长按。这次按压仍可能是点一下时返回 true；
    // 此后直到全部手指抬起，不再产生任何动作，抬起也不算点一下
    bool longPress();
    TouchStep cancel(); // 触摸被系统取消或被别的项拿走

private:
    enum class State {
        Idle,
        Pressed, // 按压中，仍可能是点一下
        Rotating,
        TwoFingers,
        WaitingForRelease, // 剩下的一根手指不起作用；再按上一根可以接着双指操作
        LongPressed,       // 全部抬起之前什么都不起作用
    };

    void updateTwoFingers(const TouchPoint& first, const TouchPoint& second, TouchStep& step);
    void updateOneFinger(const TouchPoint& point, double dragThreshold, TouchStep& step);

    State m_state = State::Idle;
    // 按压中：第一个是按下的位置。旋转：第一个是上一次的位置。双指：两根手指上一次的位置。其余状态不用
    std::array<TouchPoint, 2> m_points;
};
