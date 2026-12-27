package com.pes18.androidevolved;

import android.content.Context;
import android.net.Uri;
import android.os.Build;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.*;
import org.json.JSONObject;

/** Los drivers de Vulkan: el del telefono, Turnip (incluido, para Adreno) y los ZIP de adrenotools que importe el jugador. */
final class GpuDrivers {
    static final String SYSTEM = "system", BUNDLED = "turnip", AUTO = "auto";
    private static final String ASSET = "drivers/turnip.zip";

    static final class Driver {
        final String id, name, library; final File directory;
        Driver(String id, String name, File directory, String library) { this.id = id; this.name = name; this.directory = directory; this.library = library; }
    }
    private GpuDrivers() {}
    private static File root(Context c) { File f = new File(c.getFilesDir(), "gpu_drivers"); f.mkdirs(); return f; }

    private static boolean hasAsset(Context c) { try (InputStream in = c.getAssets().open(ASSET)) { return in != null; } catch (IOException e) { return false; } }
    static boolean adreno() { return new File("/dev/kgsl-3d0").exists(); }
    /** Turnip solo sirve en una Adreno, y los que carga adrenotools piden Android 9. */
    static boolean bundledFits(Context c) { return adreno() && Build.VERSION.SDK_INT >= 28 && hasAsset(c); }

    static List<Driver> imported(Context c) {
        List<Driver> out = new ArrayList<>();
        File[] dirs = root(c).listFiles(File::isDirectory);
        if (dirs != null) for (File d : dirs) {
            if (d.getName().startsWith(".") || d.getName().equals(BUNDLED)) continue;
            Driver x = read(d); if (x != null) out.add(x);
        }
        out.sort(Comparator.comparing(d -> d.name.toLowerCase(Locale.ROOT)));
        return out;
    }
    private static Driver read(File dir) {
        try {
            JSONObject meta = new JSONObject(new String(Files.readAllBytes(new File(dir, "driver.json").toPath()), StandardCharsets.UTF_8));
            String library = meta.getString("libraryName");
            if (!library.matches("[A-Za-z0-9_.+-]+\\.so")) return null;
            File load = new File(dir, "payload");
            return new File(load, library).isFile() ? new Driver(dir.getName(), meta.getString("name"), load, library) : null;
        } catch (Exception e) { return null; }
    }

    static String selectedId(Context c) { return GameOptions.prefs(c).getString("gpu_driver", AUTO); }
    static void select(Context c, String id) { GameOptions.prefs(c).edit().putString("gpu_driver", id).remove("gpu_report").remove("auto_driver").remove("auto_tried").commit(); GpuProfile.forget(); }

    /** El que se va a usar, o null: el del telefono. */
    static Driver active(Context c) {
        String id = selectedId(c);
        if (id.equals(SYSTEM)) return null;
        if (id.equals(AUTO)) id = automatic(c);
        if (id.equals(SYSTEM)) return null;
        if (id.equals(BUNDLED)) return bundledFits(c) ? bundled(c) : null;
        for (Driver d : imported(c)) if (d.id.equals(id)) return d;
        return null;
    }
    /** El del modo automatico: el que va mejor en esa GPU o, si ya fallo, el otro. */
    static String automatic(Context c) {
        if (!bundledFits(c)) return SYSTEM;
        return GameOptions.prefs(c).getString("auto_driver", GpuProfile.adreno8(c) ? SYSTEM : BUNDLED);
    }
    /** El automatico no ha servido: pasa al otro driver, una sola vez. */
    static boolean tryOther(Context c) {
        if (!selectedId(c).equals(AUTO) || !bundledFits(c) || GameOptions.prefs(c).getBoolean("auto_tried", false)) return false;
        String other = automatic(c).equals(SYSTEM) ? BUNDLED : SYSTEM;
        GameOptions.prefs(c).edit().putString("auto_driver", other).putBoolean("auto_tried", true).remove("gpu_report").commit();
        GpuProfile.forget(); return true;
    }
    // La partida deja una marca al arrancar y la quita al minuto y medio: si se cierra antes, la culpa puede ser del driver.
    private static File starting(Context c) { return new File(c.getFilesDir(), "arrancando"); }
    static void markStarting(Context c, boolean on) {
        try { if (on) starting(c).createNewFile(); else starting(c).delete(); } catch (IOException ignored) { }
    }
    static boolean diedStarting(Context c) { return starting(c).delete(); }

    static String describe(Context c) {
        String id = selectedId(c); Driver d = active(c);
        return (id.equals(AUTO) ? "Automático · " : "") + (d == null ? "el del teléfono" : d.name);
    }

    private static synchronized Driver bundled(Context c) {
        File dir = new File(root(c), BUNDLED);
        String stamp = BuildConfig.VERSION_CODE + "." + BuildConfig.VERSION_NAME;
        Driver d = read(dir);
        if (d != null && stamp.equals(GameOptions.prefs(c).getString("turnip_stamp", ""))) return d;
        try (InputStream in = c.getAssets().open(ASSET)) {
            if (dir.exists()) DriverArchive.delete(dir);
            d = install(c, in, dir, "Turnip (incluido)");
            GameOptions.prefs(c).edit().putString("turnip_stamp", stamp).commit();
            return d;
        } catch (Exception e) { android.util.Log.e("PES18", "turnip", e); return null; }
    }
    static Driver importZip(Context c, Uri uri) throws Exception {
        if (Build.VERSION.SDK_INT < 28) throw new IOException("Los drivers externos necesitan Android 9 o posterior.");
        try (InputStream in = c.getContentResolver().openInputStream(uri)) {
            if (in == null) throw new IOException("No se pudo abrir el ZIP.");
            return install(c, in, new File(root(c), UUID.randomUUID().toString()), null);
        }
    }
    private static Driver install(Context c, InputStream in, File target, String forcedName) throws Exception {
        File stage = new File(root(c), ".import-" + UUID.randomUUID());
        if (!stage.mkdirs()) throw new IOException("No se pudo crear la carpeta del driver.");
        try {
            DriverArchive.extract(in, stage);
            File pack = findMeta(stage);
            if (pack == null) throw new IOException("Falta meta.json: no es un driver en formato adrenotools.");
            JSONObject meta = new JSONObject(new String(Files.readAllBytes(new File(pack, "meta.json").toPath()), StandardCharsets.UTF_8));
            String library = meta.getString("libraryName");
            if (!library.matches("[A-Za-z0-9_.+-]+\\.so")) throw new IOException("El nombre de la biblioteca no es válido.");
            if (meta.optInt("minApi", 26) > Build.VERSION.SDK_INT) throw new IOException("Este driver necesita una versión más reciente de Android.");
            DriverArchive.validateLibrary(new File(pack, library));
            String name = forcedName != null ? forcedName : meta.optString("name", library).trim();
            if (name.isEmpty() || name.length() > 120) name = library;
            if (!target.mkdirs()) throw new IOException("No se pudo instalar el driver.");
            try {
                if (!pack.renameTo(new File(target, "payload"))) throw new IOException("No se pudo instalar el paquete.");
                Files.write(new File(target, "driver.json").toPath(), new JSONObject().put("name", name).put("libraryName", library).toString().getBytes(StandardCharsets.UTF_8));
                readOnly(new File(target, "payload"));
            } catch (Exception e) { DriverArchive.delete(target); throw e; }
            return new Driver(target.getName(), name, new File(target, "payload"), library);
        } finally { if (stage.exists()) DriverArchive.delete(stage); }
    }
    private static File findMeta(File dir) {
        if (new File(dir, "meta.json").isFile()) return dir;
        File[] children = dir.listFiles(File::isDirectory);
        if (children != null) for (File d : children) { File f = findMeta(d); if (f != null) return f; }
        return null;
    }
    // Android no deja cargar codigo desde un archivo que la app pueda escribir.
    private static void readOnly(File f) {
        File[] children = f.listFiles();
        if (children != null) for (File x : children) readOnly(x); else f.setReadOnly();
    }
    static void remove(Context c, Driver d) throws IOException {
        DriverArchive.delete(new File(root(c), d.id));
        if (selectedId(c).equals(d.id)) select(c, AUTO);
    }
    static void arguments(Context c, List<String> args) {
        Driver d = active(c);
        args.add("--android_native_lib_dir=" + c.getApplicationInfo().nativeLibraryDir);
        args.add("--android_tmp_dir=" + c.getCacheDir().getAbsolutePath());
        args.add("--android_gpu_driver_dir=" + (d == null ? "" : d.directory.getAbsolutePath() + "/"));
        args.add("--android_gpu_driver_name=" + (d == null ? "" : d.library));
    }
}
