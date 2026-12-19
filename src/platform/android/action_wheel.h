#pragma once

#include <cmath>

namespace fallout {

// Start at twelve o'clock and advance clockwise. A neutral stick cancels a
// stick selection but leaves a D-pad selection in place.
class ActionWheel {
public:
    explicit ActionWheel(int count)
        : count(count)
    {
    }

    static constexpr float tau = 6.28318530718f;
    int selected = -1;

    void step(int direction)
    {
        if (count == 0) return;
        if (selected < 0)
            selected = direction > 0 ? 0 : count - 1;
        else
            selected = (selected + direction + count) % count;
        steering = false;
    }

    void point(float x, float y)
    {
        const float radius = std::hypot(x, y);
        if (radius < 0.26f) {
            if (steering) selected = -1;
            steering = false;
        } else if (count && radius >= 0.52f) {
            float angle = std::atan2(x, -y);
            selected = (static_cast<int>(std::round(angle * count / tau)) + count) % count;
            steering = true;
        }
    }

private:
    int count;
    bool steering = false;
};

} // namespace fallout
