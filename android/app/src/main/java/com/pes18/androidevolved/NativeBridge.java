package com.pes18.androidevolved;

/** Las funciones de app/src/android/android_glue.cpp (libmain.so, que carga SDLActivity). */
final class NativeBridge {
    private NativeBridge() {}
    static native void setTouchState(int buttons, int leftX, int leftY, int rightX, int rightY, int leftTrigger, int rightTrigger);
    static native boolean setOption(String name, String value);
    static native void setPaused(boolean paused);
    /** Fotogramas simulados por segundo; con 60 el partido va a su velocidad. */
    static native float fps();
    /** Cuantos se han dibujado desde el arranque: con pes18_frame_skip pueden ser menos que los simulados. */
    static native long framesDrawn();
}
