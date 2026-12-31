package app.vexxed;

import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.provider.OpenableColumns;
import android.view.WindowInsetsController;

import dev.encounter.aurora.AuroraSurface;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

/** The only screen of the app. SDL runs the game in it. */
public class VexxedActivity extends SDLActivity {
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
}
