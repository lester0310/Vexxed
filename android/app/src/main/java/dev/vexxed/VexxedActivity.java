package dev.vexxed;

import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;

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
