package com.alexbatalov.fallout2ce;

import android.app.Activity;
import android.content.SharedPreferences;
import android.hardware.input.InputManager;
import android.os.Handler;
import android.os.Looper;
import android.util.SparseIntArray;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.widget.Toast;

import org.libsdl.app.SDLActivity;

import java.util.Locale;

import static android.view.KeyEvent.*;
import static android.view.MotionEvent.*;

final class Gamepad implements InputManager.InputDeviceListener {
    // Keep in sync with ControllerButton in controller_state.h.
    private static final int PRIMARY = 1;
    private static final int SECONDARY = 2;
    private static final int CHARACTER = 4;
    private static final int INVENTORY = 8;
    private static final int SKILLDEX = 16;
    private static final int R1_DOWN = 32;
    private static final int GUIDE = 64;
    private static final int SETTINGS = 128;
    private static final int CONFIRM = 256;
    private static final int BACK = 512;
    private static final int R1_UP = 1024;
    private static final int R1_CANCEL = 2048;

    private static final int NO_DEVICE = Integer.MIN_VALUE;
    private static final int SELECT_HOLD_MS = 650;
    private static final int HAT_DELAY_MS = 360;
    private static final int HAT_REPEAT_MS = 110;
    private static final String PREF_COMBAT = "combatShortcuts";
    private static final String PREF_WHEEL = "actionWheel";
    private static final String PREF_TARGETS = "cycleTargets";
    private static final String PREF_STYLE = "buttonStyle";
    // Match ButtonStyle in controller.h. Zero follows the active device.
    private static final int XBOX = 1, PLAYSTATION = 2, SWITCH = 3;
    private static final String PREF_SWAP = "swap";
    private static final String PREF_SYMBOLS = "hudSymbols";
    private static final String PREF_DEADZONE = "dead";

    // Hat and key events can arrive independently for the same direction.
    private static final int HAT_LEFT = -1;
    private static final int HAT_RIGHT = -2;

    private static native void configure(boolean swap, boolean symbols, int deadzone, boolean combatShortcuts, int style, boolean actionWheel, boolean cycleTargets);
    private static native void setConnected(boolean connected, int detectedStyle);
    private static native void clearInput();
    private static native void publish(float x, float y, float lx, float ly,
        int buttons, int wheel, boolean precision);

    private final Activity activity;
    private final InputManager inputManager;
    private final SharedPreferences preferences;
    private final SparseIntArray heldKeys = new SparseIntArray();
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable showSettings = this::openSettings;

    private float x, y, lx, ly;
    private int hat;
    private final Runnable repeatHat = new Runnable() {
        @Override public void run() {
            if (hat == 0 || !acceptsInput()) return;
            send(0, hat);
            handler.postDelayed(this, HAT_REPEAT_MS);
        }
    };
    private int analog, digital, device = NO_DEVICE;
    private boolean precision, select, resumed;

    Gamepad(Activity activity) {
        this.activity = activity;
        inputManager = activity.getSystemService(InputManager.class);
        preferences = activity.getSharedPreferences("gamepad", Activity.MODE_PRIVATE);
        configure(preferences.getBoolean(PREF_SWAP, false),
                preferences.getBoolean(PREF_SYMBOLS, true),
                preferences.getInt(PREF_DEADZONE, 16),
                preferences.getBoolean(PREF_COMBAT, true),
                preferences.getInt(PREF_STYLE, 0),
                preferences.getBoolean(PREF_WHEEL, true),
                preferences.getBoolean(PREF_TARGETS, false));
    }

    private void openSettings() {
        if (select && acceptsInput()) {
            select = false;
            send(SETTINGS, 0);
        }
    }

    void saveSettings(boolean swap, boolean symbols, int deadzone, boolean combatShortcuts, int style, boolean actionWheel, boolean cycleTargets) {
        preferences.edit()
                .putBoolean(PREF_SWAP, swap)
                .putBoolean(PREF_SYMBOLS, symbols)
                .putInt(PREF_DEADZONE, deadzone)
                .putBoolean(PREF_COMBAT, combatShortcuts)
                .putInt(PREF_STYLE, style)
                .putBoolean(PREF_WHEEL, actionWheel)
                .putBoolean(PREF_TARGETS, cycleTargets)
                .apply();
    }

    void onResume() {
        resumed = true;
        inputManager.registerInputDeviceListener(this, handler);
        refreshDevices();
    }

    void onPause() {
        resumed = false;
        inputManager.unregisterInputDeviceListener(this);
        reset();
    }

    private boolean acceptsInput() {
        return resumed && activity.hasWindowFocus();
    }

    private static int detectStyle(InputDevice pad) {
        if (pad == null) return XBOX;
        String name = pad.getName().toLowerCase(Locale.ROOT);
        if (pad.getVendorId() == 0x054c || name.contains("dualsense")
                || name.contains("dualshock") || name.contains("playstation")) return PLAYSTATION;
        if (pad.getVendorId() == 0x057e || name.contains("joy-con")
                || name.contains("switch pro") || name.contains("nintendo")) return SWITCH;
        return XBOX;
    }

    private void refreshDevices() {
        InputDevice candidate = null;
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice input = InputDevice.getDevice(id);
            if (input == null || input.isVirtual() || !(input.supportsSource(InputDevice.SOURCE_GAMEPAD)
                    || input.supportsSource(InputDevice.SOURCE_JOYSTICK))) continue;
            if (candidate == null || id == device) candidate = input;
            if (id == device) break;
        }
        setConnected(candidate != null, detectStyle(candidate));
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
            setConnected(true, detectStyle(InputDevice.getDevice(id)));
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
        device = NO_DEVICE;
        clearInput();
    }

    private void send(int shortcut, int wheel) {
        publish(x, y, lx, ly, analog | digital | shortcut, wheel, precision);
    }

    private int trigger(float v, int bit) {
        return v >= ((analog & bit) == 0 ? .38f : .20f) ? bit : 0;
    }

    boolean handleMotionEvent(MotionEvent e) {
        if (!acceptsInput() || !e.isFromSource(InputDevice.SOURCE_JOYSTICK) || e.getAction() != ACTION_MOVE) return false;
        useDevice(e.getDeviceId());
        x = e.getAxisValue(AXIS_Z);
        y = e.getAxisValue(AXIS_RZ);
        lx = e.getAxisValue(AXIS_X);
        ly = e.getAxisValue(AXIS_Y);
        updateHat(Math.round(e.getAxisValue(AXIS_HAT_X)), -Math.round(e.getAxisValue(AXIS_HAT_Y)));
        updateTriggers(e);
        send(0, 0);
        return true;
    }

    private void updateHat(int horizontal, int direction) {
        forwardKey(HAT_LEFT, KEYCODE_DPAD_LEFT, horizontal < 0);
        forwardKey(HAT_RIGHT, KEYCODE_DPAD_RIGHT, horizontal > 0);
        if (hat == direction) return;
        handler.removeCallbacks(repeatHat);
        hat = direction;
        if (hat != 0) {
            send(0, hat);
            handler.postDelayed(repeatHat, HAT_DELAY_MS);
        }
    }

    private void updateTriggers(MotionEvent e) {
        // A single trigger can produce both a digital key and two axis aliases.
        for (int i = 0; i <= e.getHistorySize(); i++) {
            int next = trigger(Math.max(axis(e, AXIS_RTRIGGER, i), axis(e, AXIS_GAS, i)), PRIMARY)
                | trigger(Math.max(axis(e, AXIS_LTRIGGER, i), axis(e, AXIS_BRAKE, i)), SECONDARY);
            if (analog != next) {
                analog = next;
                // Keep short taps between samples. The caller publishes the final state.
                if (i < e.getHistorySize()) send(0, 0);
            }
        }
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

    boolean handleKeyEvent(KeyEvent e) {
        if (!acceptsInput()) return false;
        int code = e.getKeyCode();
        if (!KeyEvent.isGamepadButton(code) && !e.isFromSource(InputDevice.SOURCE_GAMEPAD)) {
            InputDevice input = e.getDevice();
            if (input == null || !input.supportsSource(InputDevice.SOURCE_JOYSTICK)) return false;
        }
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
                Toast.makeText(activity, precision ? R.string.cursor_precision : R.string.cursor_normal, Toast.LENGTH_SHORT).show();
            }
            break;
        case KEYCODE_BUTTON_SELECT:
            if (first) {
                select = true;
                handler.postDelayed(showSettings, SELECT_HOLD_MS);
            } else if (!down && select) {
                handler.removeCallbacks(showSettings);
                select = false;
                if (!e.isCanceled()) send(CHARACTER, 0);
            }
            break;
        case KEYCODE_BUTTON_X: if (first) send(INVENTORY, 0); break;
        case KEYCODE_BUTTON_Y: if (first) send(SKILLDEX, 0); break;
        case KEYCODE_BUTTON_R1:
            if (first) send(R1_DOWN, 0);
            else if (!down) send(e.isCanceled() ? R1_CANCEL : R1_UP, 0);
            break;
        case KEYCODE_BUTTON_L1:
            forwardKey(code, KEYCODE_SHIFT_LEFT, down);
            break;
        case KEYCODE_DPAD_UP:
        case KEYCODE_DPAD_DOWN:
            if (down && hat == 0) send(0, code == KEYCODE_DPAD_UP ? 1 : -1);
            break;
        case KEYCODE_BUTTON_A:
        case KEYCODE_BUTTON_B:
            // Resolve these on the game thread so menus keep Confirm and Back.
            if (first) send(code == KEYCODE_BUTTON_A ? CONFIRM : BACK, 0);
            break;
        case KEYCODE_DPAD_LEFT:
        case KEYCODE_DPAD_RIGHT:
        case KEYCODE_BUTTON_START:
            forwardKey(code, code == KEYCODE_BUTTON_START ? KEYCODE_ESCAPE : code, down);
            break;
        default: return false;
        }
        return true;
    }
}
