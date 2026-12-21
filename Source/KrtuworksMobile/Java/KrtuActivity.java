package com.krtuworks.sdk.mobile;

import android.app.Activity;

import com.epicgames.unreal.GameActivity;

/** The running activity of the game, as Unreal names it. The helpers of this package ask for it here and know no engine. */
final class KrtuActivity {
    private KrtuActivity() {}

    static Activity get() {
        return GameActivity._activity;
    }
}
