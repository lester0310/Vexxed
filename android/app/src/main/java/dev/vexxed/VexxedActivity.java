package dev.vexxed;

import android.content.Context;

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
}
