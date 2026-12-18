#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>

namespace fallout {

// Keep these flags in sync with Gamepad.java.
// Triggers stay down until released. Shortcuts fire once per press.
enum ControllerButton : unsigned {
    kPrimary = 1,
    kSecondary = 2,
    kCharacter = 4,
    kInventory = 8,
    kSkilldex = 16,
    kR1Down = 32,
    kGuide = 64,
    kSettings = 128,
    kConfirm = 256,
    kBack = 512,
    kR1Up = 1024,
    kR1Cancel = 2048,

    // Actions resolved from the order of button events.
    kCycleAttack = 4096,
    kSwapHands = 8192
};

// Android publishes state on the UI thread. Only the game thread advances time.
class ControllerState {
public:
    struct Sample {
        int dx = 0, dy = 0, panX = 0, panY = 0, wheel = 0;
        unsigned buttons = 0;
    };

    void update(float x, float y, float lx, float ly, unsigned buttons,
        int wheel, bool precise, int deadzone)
    {
        std::lock_guard<std::mutex> lock(guard);
        const float magnitude = std::hypot(x, y);
        const float dead = std::clamp(deadzone, 5, 40) / 100.f;
        float speed = 0;
        if (magnitude > dead) {
            float t = (std::min(1.f, magnitude) - dead) / (1 - dead);
            speed = (precise ? 0.23f : 1.f) * (0.1f * t + 1.1f * t * t) / magnitude;
        }
        vx = x * speed;
        vy = y * speed;
        if (!speed) rx = ry = 0;
        if (std::hypot(lx, ly) > std::max(dead, .32f)) {
            panX = std::abs(lx) < .28f ? 0 : (lx > 0 ? 1 : -1);
            panY = std::abs(ly) < .28f ? 0 : (ly > 0 ? 1 : -1);
        } else {
            panX = panY = 0;
            panning = false;
        }
        // Wait for R1 release so swapping hands never cycles the attack first.
        if (buttons & kR1Down) cyclePending = true;
        if (cyclePending && (buttons & kInventory)) {
            buttons = (buttons & ~kInventory) | kSwapHands;
            cyclePending = false;
        }
        if (buttons & (kR1Up | kR1Cancel)) {
            if (cyclePending && (buttons & kR1Up)) buttons |= kCycleAttack;
            cyclePending = false;
        }
        buttons &= ~(kR1Down | kR1Up | kR1Cancel);

        // Preserve short taps that begin and end between two game ticks.
        tapped |= buttons & ~held;
        // Only triggers stay down. Every other bit is a one-shot action.
        held = buttons & (kPrimary | kSecondary);
        pendingWheel += wheel;
    }

    void reset()
    {
        std::lock_guard<std::mutex> lock(guard);
        cyclePending = false;
        vx = vy = rx = ry = 0;
        panX = panY = pendingWheel = held = tapped = 0;
        panning = false;
        last = 0;
    }

    Sample read(uint32_t now, int width)
    {
        std::lock_guard<std::mutex> lock(guard);
        Sample s;
        float step = std::min(now - last, 32u) * (width / 1280.f);
        last = now;
        rx += step * vx;
        ry += step * vy;
        s.dx = static_cast<int>(rx);
        s.dy = static_cast<int>(ry);
        rx -= s.dx;
        ry -= s.dy;
        s.buttons = held | tapped;
        tapped = 0;
        s.wheel = pendingWheel;
        pendingWheel = 0;
        if ((panX || panY) && (!panning || now - lastPan >= 48)) {
            s.panX = panX;
            s.panY = panY;
            panning = true;
            lastPan = now;
        }
        return s;
    }

private:
    bool cyclePending = false;
    std::mutex guard;
    float vx = 0, vy = 0, rx = 0, ry = 0;
    unsigned held = 0, tapped = 0;
    int panX = 0, panY = 0, pendingWheel = 0;
    uint32_t last = 0, lastPan = 0;
    bool panning = false;
};
} // namespace fallout
