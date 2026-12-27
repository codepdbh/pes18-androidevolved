package com.pes18.androidevolved;

import android.app.Service;
import android.content.Intent;
import android.os.*;

/** Prueba el driver elegido en un proceso aparte: abre Vulkan, crea un dispositivo y devuelve lo que soporta (JSON). */
public final class GpuProbeService extends Service {
    static final String EXTRA_REPLY = "reply";
    private static native String nativeProbe(String hooks, String temp, String directory, String library);

    @Override public IBinder onBind(Intent intent) { return null; }
    @Override public int onStartCommand(Intent intent, int flags, int id) {
        ResultReceiver reply = intent == null ? null : intent.getParcelableExtra(EXTRA_REPLY);
        new Thread(() -> {
            String json;
            try {
                System.loadLibrary("pes18_probe");
                GpuDrivers.Driver d = GpuDrivers.active(this);
                json = nativeProbe(getApplicationInfo().nativeLibraryDir, getCacheDir().getAbsolutePath(), d == null ? "" : d.directory.getAbsolutePath() + "/", d == null ? "" : d.library);
            } catch (Throwable e) { json = "{\"error\":\"" + String.valueOf(e).replace('"', '\'').replace('\\', '/') + "\"}"; }
            Bundle b = new Bundle(); b.putString("json", json);
            if (reply != null) reply.send(0, b);
            // Lo que el cargador deja en el proceso se va con el.
            new Handler(Looper.getMainLooper()).postDelayed(() -> android.os.Process.killProcess(android.os.Process.myPid()), 300);
        }, "probe").start();
        return START_NOT_STICKY;
    }
}
