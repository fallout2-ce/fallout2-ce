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
    kSwapHands = 8192,
    kMap = 16384,
    kPipBoy = 32768
};

// Android publishes state on the UI thread. Only the game thread advances time.
class ControllerState {
public:
    struct Sample {
        int dx = 0, dy = 0, wheel = 0;
        unsigned buttons = 0;
        bool waitingForChord = false;
        float stickX = 0, stickY = 0;
        unsigned generation = 0;
    };

    void update(float x, float y, float lx, float ly, unsigned buttons,
        int wheel, bool precise, int deadzone)
    {
        std::lock_guard<std::mutex> lock(guard);
        stickX = x;
        stickY = y;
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
        if (std::hypot(lx, ly) > dead) {
            // Divide the stick into eight directions, 22.5 degrees to either side.
            constexpr float diagonalThreshold = 0.41421356f; // tan(22.5 degrees)
            panX = std::abs(lx) < std::abs(ly) * diagonalThreshold ? 0 : (lx > 0 ? 1 : -1);
            panY = std::abs(ly) < std::abs(lx) * diagonalThreshold ? 0 : (ly > 0 ? 1 : -1);
        } else {
            panX = panY = 0;
            panning = false;
        }
        // A chord consumes R1 so releasing it won't also cycle the attack.
        if (buttons & kR1Down) cyclePending = true;
        if (cyclePending) {
            if (buttons & kInventory)
                buttons = (buttons & ~kInventory) | kSwapHands;
            else if (buttons & kSkilldex)
                buttons = (buttons & ~kSkilldex) | kMap;
            else if (buttons & kConfirm)
                buttons = (buttons & ~kConfirm) | kPipBoy;
            if (buttons & (kSwapHands | kMap | kPipBoy)) cyclePending = false;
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
        ++generation;
        stickX = stickY = 0;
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
        s.waitingForChord = cyclePending;
        s.stickX = stickX;
        s.stickY = stickY;
        s.generation = generation;
        tapped = 0;
        s.wheel = pendingWheel;
        pendingWheel = 0;
        return s;
    }

    struct Pan {
        int x, y;
    };

    Pan readPan(uint32_t now)
    {
        std::lock_guard<std::mutex> lock(guard);
        if ((!panX && !panY) || (panning && now - lastPan < 48)) return { 0, 0 };
        panning = true;
        lastPan = now;
        return { panX, panY };
    }

private:
    unsigned generation = 0;
    float stickX = 0, stickY = 0;
    bool cyclePending = false;
    std::mutex guard;
    float vx = 0, vy = 0, rx = 0, ry = 0;
    unsigned held = 0, tapped = 0;
    int panX = 0, panY = 0, pendingWheel = 0;
    uint32_t last = 0, lastPan = 0;
    bool panning = false;
};
} // namespace fallout
