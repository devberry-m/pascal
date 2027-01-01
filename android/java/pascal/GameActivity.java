package pascal;

import android.content.Context;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.Display;
import android.view.KeyEvent;
import android.view.Surface;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Toast;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLControllerManager;

/** The app around the game, which is a library. src/ui/android.c is the game's side of it. */
public final class GameActivity extends SDLActivity implements DisplayManager.DisplayListener {
    private static final String TAG = "Pascal";
    private TouchPad pad;
    private LowerScreen lower;
    private boolean lowerWanted, started, resumed, choosing;
    private final Runnable focusGrabber = this::takeFocus;

    static native void lowerSurface(Surface surface);
    static native void lowerTap(float x, float y);
    /** The buttons held down, with the numbers of SDL_GamepadButton, and TouchPad.MAP and BOOK. */
    static native void touchButtons(int held);
    /** A finger is on the screen while its buttons are hidden. */
    static native void touched();

    @Override
    protected String[] getLibraries() {
        return new String[] {"main"};
    }

    @Override
    protected void onCreate(Bundle state) {
        // Saves and settings lie where the player can reach them over USB; picked ROM/patch copies stay in getFilesDir.
        File privateFolder = getFilesDir();
        File folder = getExternalFilesDir(null);
        if (folder == null) folder = privateFolder;
        try {
            unpack(folder);
        } catch (IOException | PackageManager.NameNotFoundException e) {
            Log.e(TAG, "The game's files could not be written", e);
            Toast.makeText(this, "Pascal could not unpack its files. Please check the free storage.", Toast.LENGTH_LONG).show();
            super.onCreate(state); // Android ends an app that leaves this out, before the message can be seen.
            finish();
            return;
        }
        super.onCreate(state);
        if (mLayout == null) return;
        nativeSetenv("SNESRECOMP_DATA_DIR", folder.getPath());
        if (privateFolder != null) nativeSetenv("SNESRECOMP_PRIVATE_DIR", privateFolder.getPath());
        if (hasLowerScreen()) nativeSetenv("PASCAL_LOWER_SCREEN", "1");
        pad = new TouchPad(this);
        mLayout.addView(pad, new android.widget.RelativeLayout.LayoutParams(-1, -1));
        displays().registerDisplayListener(this, null);
        if (Build.VERSION.SDK_INT >= 30) keepBarsHidden();
    }

    /** SDL sometimes leaves the status bar over the game, when the game's window follows the launcher's. */
    private void keepBarsHidden() {
        getWindow().getDecorView().setOnApplyWindowInsetsListener((view, insets) -> {
            if (insets.isVisible(WindowInsets.Type.statusBars()) || insets.isVisible(WindowInsets.Type.navigationBars()))
                view.post(() -> {
                    WindowInsetsController bars = getWindow().getInsetsController();
                    if (bars == null) return;
                    bars.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                    bars.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                });
            return view.onApplyWindowInsets(insets);
        });
    }

    /** Writes the files the game comes with, after an installation or an update. The player's own stay. */
    private void unpack(File folder) throws IOException, PackageManager.NameNotFoundException {
        String version = Long.toString(getPackageManager().getPackageInfo(getPackageName(), 0).lastUpdateTime);
        File stamp = new File(folder, ".unpacked");
        if (stamp.exists() && version.equals(new String(Files.readAllBytes(stamp.toPath()), StandardCharsets.UTF_8)))
            return;
        Files.deleteIfExists(stamp.toPath());
        byte[] buffer = new byte[65536];
        try (InputStream asset = getAssets().open("content.zip"); ZipInputStream zip = new ZipInputStream(asset)) {
            for (ZipEntry entry; (entry = zip.getNextEntry()) != null; ) {
                if (entry.isDirectory()) continue;
                File file = new File(folder, entry.getName());
                if (!file.getCanonicalPath().startsWith(folder.getCanonicalPath() + File.separator))
                    throw new IOException(entry.getName());
                file.getParentFile().mkdirs();
                File part = new File(file.getParentFile(), "." + file.getName() + ".part");
                try (FileOutputStream out = new FileOutputStream(part)) {
                    for (int n; (n = zip.read(buffer)) > 0; ) out.write(buffer, 0, n);
                }
                Files.move(part.toPath(), file.toPath(), StandardCopyOption.REPLACE_EXISTING);
            }
        }
        Files.write(stamp.toPath(), version.getBytes(StandardCharsets.UTF_8));
    }

    @Override
    protected void onStart() {
        super.onStart();
        started = true;
        placeLower();
    }

    @Override
    protected void onResume() {
        super.onResume();
        resumed = true;
    }

    @Override
    protected void onPause() {
        resumed = false;
        if (pad != null) pad.removeCallbacks(focusGrabber);
        super.onPause();
    }

    @Override
    protected void onStop() {
        started = false;
        if (pad != null) pad.removeCallbacks(focusGrabber);
        placeLower();
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        displays().unregisterDisplayListener(this);
        super.onDestroy();
        System.exit(0); // the library cannot start a second time
    }

    /** SDL would turn a window that can change its size with the device. */
    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }

    /** Back opens and closes the settings, as Esc does on a keyboard. */
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (event.getKeyCode() != KeyEvent.KEYCODE_BACK || SDLControllerManager.isDeviceSDLJoystick(event.getDeviceId()))
            return super.dispatchKeyEvent(event);
        if (event.getAction() == KeyEvent.ACTION_UP) onNativeKeyUp(KeyEvent.KEYCODE_ESCAPE);
        else if (event.getRepeatCount() == 0) onNativeKeyDown(KeyEvent.KEYCODE_ESCAPE);
        return true;
    }

    /** Called while the system file picker is open so focus stays with it. */
    @SuppressWarnings("unused")
    private void setChoosing(boolean on) {
        runOnUiThread(() -> {
            choosing = on;
            if (on && pad != null) pad.removeCallbacks(focusGrabber);
        });
    }

    /** Called by the game when either changes. */
    @SuppressWarnings("unused")
    private void show(int buttons, boolean lowerScreen) {
        runOnUiThread(() -> {
            pad.show(buttons);
            lowerWanted = lowerScreen;
            placeLower();
        });
    }

    // ---- Requests to a server, for achievements ----

    static native void answered(long request, int status, byte[] body);

    /** Called by the game. The answer comes from a thread of its own; a status of -1 means there was none. */
    @SuppressWarnings("unused")
    private static void ask(long request, byte[] url, byte[] post, byte[] type, byte[] agent) {
        new Thread(() -> {
            int status = -1;
            byte[] body = null;
            HttpURLConnection server = null;
            try {
                server = (HttpURLConnection) new URL(text(url)).openConnection();
                server.setConnectTimeout(15000);
                server.setReadTimeout(30000);
                server.setRequestProperty("User-Agent", text(agent));
                if (post != null) {
                    server.setDoOutput(true); // which makes it a POST
                    if (type != null) server.setRequestProperty("Content-Type", text(type));
                    server.setFixedLengthStreamingMode(post.length);
                    try (OutputStream out = server.getOutputStream()) {
                        out.write(post);
                    }
                }
                int answer = server.getResponseCode();
                body = readAll(answer < 400 ? server.getInputStream() : server.getErrorStream());
                status = answer;
            } catch (IOException | RuntimeException e) {
                Log.w(TAG, "No answer from the server: " + e.getClass().getSimpleName()); // the address can hold a token
            } finally {
                if (server != null) server.disconnect();
            }
            answered(request, status, body);
        }, "Request").start();
    }

    private static String text(byte[] bytes) {
        return new String(bytes, StandardCharsets.UTF_8);
    }

    private static byte[] readAll(InputStream from) throws IOException {
        ByteArrayOutputStream all = new ByteArrayOutputStream();
        if (from == null) return new byte[0];
        byte[] buffer = new byte[16384];
        try (InputStream in = from) {
            for (int n; (n = in.read(buffer)) > 0; ) all.write(buffer, 0, n);
        }
        return all.toByteArray();
    }

    // ---- The lower screen ----

    private DisplayManager displays() {
        return (DisplayManager) getSystemService(Context.DISPLAY_SERVICE);
    }

    /** The screen the game is not on. Its number differs from one device to the next. */
    private Display otherDisplay() {
        int own = getWindowManager().getDefaultDisplay().getDisplayId();
        Display found = null;
        for (Display display : displays().getDisplays()) {
            if (display.getDisplayId() == own || display.getState() == Display.STATE_OFF) continue;
            if ((display.getFlags() & Display.FLAG_PRESENTATION) != 0) return display;
            if ((display.getFlags() & Display.FLAG_PRIVATE) == 0 && found == null) found = display;
        }
        return found;
    }

    /** Whether the other screen is a handheld's lower one. A television is wide, and there the game belongs. */
    private boolean hasLowerScreen() {
        Display display = otherDisplay();
        if (display == null) return false;
        float w = display.getMode().getPhysicalWidth(), h = display.getMode().getPhysicalHeight();
        return Math.max(w, h) < 1.5f * Math.min(w, h);
    }

    private void placeLower() {
        Display display = lowerWanted && started ? otherDisplay() : null;
        if (lower != null && display != null && lower.getDisplay().getDisplayId() == display.getDisplayId()
                && lower.isShowing()) return;
        if (lower != null) lower.dismiss();
        lower = null;
        if (pad != null) pad.removeCallbacks(focusGrabber);
        if (display == null) return;
        try {
            LowerScreen screen = new LowerScreen(this, display);
            screen.show();
            lower = screen;
            if (!choosing && pad != null) pad.postDelayed(focusGrabber, 1000);
        } catch (WindowManager.InvalidDisplayException | WindowManager.BadTokenException e) {
            Log.w(TAG, "The second screen cannot be used", e);
        }
    }

    /** Buttons go to one screen only. A screen that is new has its own list of apps, which takes them unseen. */
    private void takeFocus() {
        if (started && resumed && !choosing && !isInMultiWindowMode() && lower != null && !hasWindowFocus()) {
            Intent focus = new Intent(this, GameActivity.class);
            focus.addFlags(Intent.FLAG_ACTIVITY_REORDER_TO_FRONT | Intent.FLAG_ACTIVITY_SINGLE_TOP);
            startActivity(focus);
        }
    }

    @Override
    public void onDisplayAdded(int id) {
        placeLower();
    }

    @Override
    public void onDisplayRemoved(int id) {
        placeLower();
    }

    @Override
    public void onDisplayChanged(int id) {
        placeLower();
    }
}
