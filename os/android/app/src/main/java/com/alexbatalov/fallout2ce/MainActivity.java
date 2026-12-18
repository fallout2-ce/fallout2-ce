package com.alexbatalov.fallout2ce;

import android.content.Intent;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.MotionEvent;

import org.libsdl.app.SDLActivity;

import java.io.File;

public class MainActivity extends SDLActivity {
    private boolean noExit;
    private Gamepad gamepad;

    // Called by controller.cc on the game thread.
    private void saveControllerSettings(boolean swap, boolean symbols, int deadzone, boolean combatShortcuts, int style, boolean actionWheel, boolean cycleTargets) {
        gamepad.saveSettings(swap, symbols, deadzone, combatShortcuts, style, actionWheel, cycleTargets);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        return (gamepad != null && gamepad.handleKeyEvent(event)) || super.dispatchKeyEvent(event);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        return (gamepad != null && gamepad.handleMotionEvent(event)) || super.dispatchGenericMotionEvent(event);
    }

    @Override
    public void onWindowFocusChanged(boolean focused) {
        if (!focused && gamepad != null) gamepad.reset();
        super.onWindowFocusChanged(focused);
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (gamepad != null) gamepad.onResume();
    }

    @Override
    protected void onPause() {
        if (gamepad != null) gamepad.onPause();
        super.onPause();
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        if (mBrokenLibraries) return;
        final File externalFilesDir = getExternalFilesDir(null);

        final File configFile = new File(externalFilesDir, "fallout2.cfg");
        if (!configFile.exists()) {
            final File masterDatFile = new File(externalFilesDir, "master.dat");
            final File critterDatFile = new File(externalFilesDir, "critter.dat");
            if (!masterDatFile.exists() || !critterDatFile.exists()) {
                final Intent intent = new Intent(this, ImportActivity.class);
                startActivity(intent);

                noExit = true;
                finish();
                return;
            }
        }

        gamepad = new Gamepad(this);
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();

        if (!noExit) {
            // Needed to make sure libc calls exit handlers, which releases
            // in-game resources.
            System.exit(0);
        }
    }

    @Override
    protected String[] getLibraries() {
        return new String[]{
            "fallout2-ce",
        };
    }
}
