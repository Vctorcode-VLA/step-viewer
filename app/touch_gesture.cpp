#include "app/touch_gesture.h"

#include <cmath>

namespace {

constexpr double kMinPinchDistance = 1.0; // 两指几乎重合时距离之比没有意义，不缩放

double Distance(const TouchPoint& a, const TouchPoint& b)
{
    return std::hypot(b.x - a.x, b.y - a.y);
}

} // namespace

TouchStep TouchGesture::update(const std::vector<TouchPoint>& points, double dragThreshold)
{
    TouchStep step;
    if (points.empty()) {
        if (m_state == State::Pressed) {
            step.press = TouchStep::Press::Tapped;
            step.pressX = m_points[0].x;
            step.pressY = m_points[0].y;
        }
        m_state = State::Idle;
    } else if (m_state == State::LongPressed) {
        // 等全部抬起
    } else if (points.size() >= 2) {
        updateTwoFingers(points[0], points[1], step);
    } else {
        updateOneFinger(points[0], dragThreshold, step);
    }
    return step;
}

bool TouchGesture::longPress()
{
    if (m_state != State::Pressed) {
        return false;
    }
    m_state = State::LongPressed;
    return true;
}

TouchStep TouchGesture::cancel()
{
    TouchStep step;
    if (m_state == State::Pressed) {
        step.press = TouchStep::Press::Ended;
    }
    m_state = State::Idle;
    return step;
}

void TouchGesture::updateTwoFingers(const TouchPoint& first, const TouchPoint& second, TouchStep& step)
{
    const bool areSameFingers = (first.id == m_points[0].id && second.id == m_points[1].id)
        || (first.id == m_points[1].id && second.id == m_points[0].id);
    if (m_state == State::TwoFingers && areSameFingers) {
        step.zoomX = (first.x + second.x) / 2.0;
        step.zoomY = (first.y + second.y) / 2.0;
        step.panX = step.zoomX - (m_points[0].x + m_points[1].x) / 2.0;
        step.panY = step.zoomY - (m_points[0].y + m_points[1].y) / 2.0;
        const double oldDistance = Distance(m_points[0], m_points[1]);
        const double newDistance = Distance(first, second);
        if (oldDistance > kMinPinchDistance && newDistance > kMinPinchDistance) {
            step.zoomFactor = newDistance / oldDistance;
        }
    } else if (m_state == State::Pressed) {
        step.press = TouchStep::Press::Ended;
    }
    m_state = State::TwoFingers;
    m_points = {first, second}; // 手指增减时重新取基准，避免画面跳动
}

void TouchGesture::updateOneFinger(const TouchPoint& point, double dragThreshold, TouchStep& step)
{
    const bool isSameFinger = point.id == m_points[0].id;
    switch (m_state) {
    case State::Idle:
        m_state = State::Pressed;
        m_points[0] = point;
        step.press = TouchStep::Press::Began;
        step.pressX = point.x;
        step.pressY = point.y;
        break;
    case State::Pressed:
        if (!isSameFinger) { // 一抬一按落在同一次更新里
            m_state = State::WaitingForRelease;
            step.press = TouchStep::Press::Ended;
        } else if (Distance(m_points[0], point) > dragThreshold) {
            m_state = State::Rotating;
            m_points[0] = point; // 从这里算起，开始旋转时画面不跳
            step.press = TouchStep::Press::Ended;
        }
        break;
    case State::Rotating:
        if (!isSameFinger) {
            m_state = State::WaitingForRelease;
        } else {
            step.rotateX = point.x - m_points[0].x;
            step.rotateY = point.y - m_points[0].y;
            m_points[0] = point;
        }
        break;
    case State::TwoFingers:
        m_state = State::WaitingForRelease;
        break;
    case State::WaitingForRelease:
    case State::LongPressed:
        break;
    }
}
