package app.vexxed;

import android.content.ClipData;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.MediaStore;
import android.provider.OpenableColumns;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;

import dev.encounter.aurora.AuroraSurface;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;

/** The only screen of the app. SDL runs the game in it. */
public class VexxedActivity extends SDLActivity {
    /** How long the bars of the system stay after a swipe, in milliseconds. */
    private static final long BARS_TIME = 2000;

    /** Whether the bars are shown and will be hidden soon. Other changes of the screen must not start the time again. */
    private boolean willHideBars;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
            return;
        }
        View all = getWindow().getDecorView();
        all.setOnApplyWindowInsetsListener((view, insets) -> {
            boolean hasBars = insets.isVisible(WindowInsets.Type.statusBars()) || insets.isVisible(WindowInsets.Type.navigationBars());
            if (hasBars && !willHideBars) {
                willHideBars = true;
                view.postDelayed(() -> {
                    willHideBars = false;
                    hideBarsNow();
                }, BARS_TIME);
            }
            return view.onApplyWindowInsets(insets);
        });
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            hideBarsNow();
        }
    }

    /**
     * Hides the bars of the system. While Back works at once, a swipe shows them for good, and the flags that SDL sets again do not hide
     * them: for Android those flags did not change.
     */
    private void hideBarsNow() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
            return;
        }
        WindowInsetsController bars = getWindow().getInsetsController();
        if (bars != null) {
            bars.hide(WindowInsets.Type.systemBars());
        }
    }

    /** SDL is inside of libvexxed.so. */
    @Override
    protected String[] getLibraries() {
        return new String[] {"vexxed"};
    }

    /** Aurora must know when Android takes the surface away. */
    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new AuroraSurface(context);
    }

    /**
     * Whether the back gesture works at once. Otherwise the first swipe from the side only shows the bars of the system, and Back takes
     * a second one. Android 10 always needs two. Called from src/app/platform.cpp.
     */
    public void setBackAtOnce(boolean isAtOnce) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
            return;
        }
        runOnUiThread(() -> {
            WindowInsetsController bars = getWindow().getInsetsController();
            if (bars != null) {
                bars.setSystemBarsBehavior(isAtOnce ? WindowInsetsController.BEHAVIOR_DEFAULT
                        : WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        });
    }

    /** The name of a file that the player has chosen, or "". Called from src/app/platform.cpp. */
    public String nameOfFile(String uri) {
        String[] wanted = {OpenableColumns.DISPLAY_NAME};
        try (Cursor found = getContentResolver().query(Uri.parse(uri), wanted, null, null, null)) {
            if (found != null && found.moveToFirst() && !found.isNull(0)) {
                return found.getString(0);
            }
        } catch (RuntimeException e) {
            // Without the name, the import still works.
        }
        return "";
    }

    /** What is at this address, or nothing. It waits for the answer. Called from src/app/platform.cpp, by a thread of its own. */
    public byte[] readWebPage(String address) {
        final int most = 4000000;
        HttpURLConnection connection = null;
        try {
            connection = (HttpURLConnection) new URL(address).openConnection();
            connection.setConnectTimeout(10000);
            connection.setReadTimeout(10000);
            connection.setRequestProperty("User-Agent", "Vexxed");
            if (connection.getResponseCode() != HttpURLConnection.HTTP_OK) {
                return new byte[0];
            }
            ByteArrayOutputStream all = new ByteArrayOutputStream();
            try (InputStream in = connection.getInputStream()) {
                byte[] part = new byte[8192];
                for (int n; (n = in.read(part)) > 0 && all.size() < most;) {
                    all.write(part, 0, n);
                }
            }
            return all.toByteArray();
        } catch (IOException | RuntimeException e) {
            return new byte[0]; // without a connection, nobody is told of a new version
        } finally {
            if (connection != null) {
                connection.disconnect();
            }
        }
    }

    /**
     * Writes a text file into Downloads, where the player finds it again, and asks which app gets it. False if it cannot be written.
     * Called from src/app/platform.cpp.
     */
    public boolean shareText(String name, byte[] text) {
        ContentValues about = new ContentValues();
        about.put(MediaStore.MediaColumns.DISPLAY_NAME, name);
        about.put(MediaStore.MediaColumns.MIME_TYPE, "text/plain");
        about.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS);
        try {
            Uri file = getContentResolver().insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, about);
            if (file == null) {
                return false;
            }
            try (OutputStream out = getContentResolver().openOutputStream(file)) {
                if (out == null) {
                    return false;
                }
                out.write(text);
            }
            Intent send = new Intent(Intent.ACTION_SEND);
            send.setType("text/plain");
            send.putExtra(Intent.EXTRA_STREAM, file);
            send.setClipData(ClipData.newRawUri(name, file)); // so that the chosen app may read it
            send.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            runOnUiThread(() -> startActivity(Intent.createChooser(send, null)));
            return true;
        } catch (IOException | RuntimeException e) {
            return false;
        }
    }
}
