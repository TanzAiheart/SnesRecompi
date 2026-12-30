package @PACKAGE@;

import android.app.Activity;

import io.snesrecomp.app.SnesLauncherActivity;

/** The engine's first screen. What this game adds goes here: snesrecomp/docs/ANDROID_APP.md. */
public class LauncherActivity extends SnesLauncherActivity {
    @Override protected String romName() { return BuildConfig.ROM_FILE; }
    @Override protected String romSha256() { return BuildConfig.ROM_SHA256; }
    @Override protected Class<? extends Activity> gameActivity() { return GameActivity.class; }
}
