package com.alexbatalov.fallout2ce;

import android.content.Intent;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.MotionEvent;

import org.libsdl.app.SDLActivity;

import java.io.File;

public class MainActivity extends SDLActivity {
    private boolean noExit;
    private Gamepad pad;

    // Called from the game thread after the player accepts the settings.
    public void saveControllerSettings(boolean swap, boolean symbols, int deadzone) {
        getSharedPreferences("gamepad", MODE_PRIVATE).edit()
            .putBoolean("swap", swap)
            .putBoolean("hudSymbols", symbols)
            .putInt("dead", deadzone)
            .apply();
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        return (pad != null && hasWindowFocus() && pad.key(event)) || super.dispatchKeyEvent(event);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        return (pad != null && hasWindowFocus() && pad.motion(event)) || super.dispatchGenericMotionEvent(event);
    }

    @Override
    public void onWindowFocusChanged(boolean focused) {
        if (!focused && pad != null) pad.reset();
        super.onWindowFocusChanged(focused);
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (pad != null) pad.listen(true);
    }

    @Override
    protected void onPause() {
        if (pad != null) pad.listen(false);
        super.onPause();
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        if (mBrokenLibraries) return;
        pad = new Gamepad(this);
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
            }
        }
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
