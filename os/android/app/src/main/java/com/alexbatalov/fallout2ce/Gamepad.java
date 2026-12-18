package com.alexbatalov.fallout2ce;

import android.app.Activity;
import android.content.SharedPreferences;
import android.hardware.input.InputManager;
import android.os.Handler;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.widget.Toast;
import android.util.SparseIntArray;
import org.libsdl.app.SDLActivity;

import static android.view.KeyEvent.*;
import static android.view.MotionEvent.*;

final class Gamepad implements InputManager.InputDeviceListener {
    // Keep in sync with ControllerButton in controller.cc.
    private static final int PRIMARY = 1;
    private static final int SECONDARY = 2;
    private static final int CHARACTER = 4;
    private static final int INVENTORY = 8;
    private static final int SKILLDEX = 16;
    private static final int CYCLE_ATTACK = 32;
    private static final int GUIDE = 64;
    private static final int SETTINGS = 128;

    private static native void configure(boolean swap, boolean symbols, int deadzone);
    private static native void setConnected(boolean connected);
    private static native void clearInput();
    private static native void publish(float x, float y, float lx, float ly,
        int buttons, int wheel, boolean precision);

    private final Activity activity;
    private final SparseIntArray heldKeys = new SparseIntArray();
    private final Handler handler = new Handler();
    private final Runnable showSettings = this::openSettings;

    private void openSettings() {
        if (select && activity.hasWindowFocus()) {
            select = false;
            send(SETTINGS, 0);
        }
    }

    private float x, y, lx, ly;
    private int hat;
    private final Runnable repeatHat = new Runnable() {
        @Override public void run() {
            if (hat == 0) return;
            send(0, hat);
            handler.postDelayed(this, 110);
        }
    };
    private int analog, digital, device = Integer.MIN_VALUE;
    private boolean precision, select;

    Gamepad(Activity activity) {
        this.activity = activity;
        SharedPreferences prefs = activity.getSharedPreferences("gamepad", 0);
        configure(prefs.getBoolean("swap", false), prefs.getBoolean("hudSymbols", true),
            prefs.getInt("dead", 16));
    }

    void listen(boolean active) {
        InputManager manager = activity.getSystemService(InputManager.class);
        if (active) {
            manager.registerInputDeviceListener(this, handler);
            refreshDevices();
        } else {
            manager.unregisterInputDeviceListener(this);
            reset();
        }
    }

    private void refreshDevices() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice input = InputDevice.getDevice(id);
            if (input != null && !input.isVirtual() && (input.supportsSource(InputDevice.SOURCE_GAMEPAD)
                    || input.supportsSource(InputDevice.SOURCE_JOYSTICK))) {
                setConnected(true);
                return;
            }
        }
        setConnected(false);
    }

    @Override public void onInputDeviceRemoved(int id) {
        if (device == id) reset();
        refreshDevices();
    }

    @Override public void onInputDeviceAdded(int id) { refreshDevices(); }

    @Override public void onInputDeviceChanged(int id) {
        if (device == id) reset();
        refreshDevices();
    }

    private void useDevice(int id) {
        if (device != id) {
            reset();
            device = id;
            setConnected(true);
        }
    }

    void reset() {
        handler.removeCallbacks(showSettings);
        handler.removeCallbacks(repeatHat);
        hat = 0;
        select = false;
        for (int i = 0; i < heldKeys.size(); ++i) {
            SDLActivity.onNativeKeyUp(heldKeys.valueAt(i));
        }
        heldKeys.clear();
        x = y = lx = ly = 0;
        analog = digital = 0;
        device = Integer.MIN_VALUE;
        clearInput();
    }

    private void send(int shortcut, int wheel) {
        publish(x, y, lx, ly, analog | digital | shortcut, wheel, precision);
    }

    private int trigger(float v, int bit) {
        return v >= ((analog & bit) == 0 ? .38f : .20f) ? bit : 0;
    }

    boolean motion(MotionEvent e) {
        if (!e.isFromSource(InputDevice.SOURCE_JOYSTICK) || e.getAction() != ACTION_MOVE) return false;
        useDevice(e.getDeviceId());
        x = e.getAxisValue(AXIS_Z);
        y = e.getAxisValue(AXIS_RZ);
        lx = e.getAxisValue(AXIS_X);
        ly = e.getAxisValue(AXIS_Y);
        int horizontal = Math.round(e.getAxisValue(AXIS_HAT_X));
        forwardKey(KEYCODE_DPAD_LEFT, KEYCODE_DPAD_LEFT, horizontal < 0);
        forwardKey(KEYCODE_DPAD_RIGHT, KEYCODE_DPAD_RIGHT, horizontal > 0);
        int direction = -Math.round(e.getAxisValue(AXIS_HAT_Y));
        if (hat != direction) {
            handler.removeCallbacks(repeatHat);
            hat = direction;
            if (hat != 0) {
                send(0, hat);
                handler.postDelayed(repeatHat, 360);
            }
        }
        // A single trigger can produce both a digital key and two axis aliases.
        for (int i = 0; i <= e.getHistorySize(); i++) {
            int next = trigger(Math.max(axis(e, AXIS_RTRIGGER, i), axis(e, AXIS_GAS, i)), PRIMARY)
                | trigger(Math.max(axis(e, AXIS_LTRIGGER, i), axis(e, AXIS_BRAKE, i)), SECONDARY);
            if (analog != next) {
                analog = next;
                send(0, 0);
            }
        }
        send(0, 0);
        return true;
    }

    private float axis(MotionEvent e, int axis, int i) {
        return i == e.getHistorySize() ? e.getAxisValue(axis) : e.getHistoricalAxisValue(axis, i);
    }

    private void forwardKey(int button, int key, boolean down) {
        if (down && heldKeys.indexOfKey(button) < 0) {
            if (heldKeys.indexOfValue(key) < 0) SDLActivity.onNativeKeyDown(key);
            heldKeys.put(button, key);
        } else if (!down && heldKeys.indexOfKey(button) >= 0) {
            heldKeys.delete(button);
            if (heldKeys.indexOfValue(key) < 0) SDLActivity.onNativeKeyUp(key);
        }
    }

    boolean key(KeyEvent e) {
        int code = e.getKeyCode();
        if (!KeyEvent.isGamepadButton(code) && !e.isFromSource(InputDevice.SOURCE_GAMEPAD)
            && (e.getDevice() == null || !e.getDevice().supportsSource(InputDevice.SOURCE_JOYSTICK))) return false;
        useDevice(e.getDeviceId());
        boolean down = e.getAction() == KeyEvent.ACTION_DOWN;
        boolean first = down && e.getRepeatCount() == 0;
        switch (code) {
        case KEYCODE_BUTTON_R2:
        case KEYCODE_BUTTON_L2:
            int bit = code == KEYCODE_BUTTON_R2 ? PRIMARY : SECONDARY;
            digital = down ? digital | bit : digital & ~bit;
            send(0, 0);
            break;
        case KEYCODE_BUTTON_THUMBL: if (first) send(GUIDE, 0); break;
        case KEYCODE_BUTTON_THUMBR:
            if (first) {
                precision = !precision;
                send(0, 0);
                Toast.makeText(activity, precision ? "Precision cursor" : "Normal cursor", Toast.LENGTH_SHORT).show();
            }
            break;
        case KEYCODE_BUTTON_SELECT:
            if (first) {
                select = true;
                handler.postDelayed(showSettings, 650);
            } else if (!down && select) {
                handler.removeCallbacks(showSettings);
                select = false;
                if (!e.isCanceled()) send(CHARACTER, 0);
            }
            break;
        case KEYCODE_BUTTON_X: if (first) send(INVENTORY, 0); break;
        case KEYCODE_BUTTON_Y: if (first) send(SKILLDEX, 0); break;
        case KEYCODE_BUTTON_R1: if (first) send(CYCLE_ATTACK, 0); break;
        case KEYCODE_BUTTON_L1:
            forwardKey(code, KEYCODE_SHIFT_LEFT, down);
            break;
        case KEYCODE_DPAD_UP:
        case KEYCODE_DPAD_DOWN:
            if (down && hat == 0) send(0, code == KEYCODE_DPAD_UP ? 1 : -1);
            break;
        case KEYCODE_DPAD_LEFT:
        case KEYCODE_DPAD_RIGHT:
        case KEYCODE_BUTTON_A:
        case KEYCODE_BUTTON_B:
        case KEYCODE_BUTTON_START:
            int key = code == KEYCODE_BUTTON_A ? KEYCODE_ENTER
                : code == KEYCODE_BUTTON_START || code == KEYCODE_BUTTON_B ? KEYCODE_ESCAPE : code;
            forwardKey(code, key, down);
            break;
        default: return false;
        }
        return true;
    }

}
