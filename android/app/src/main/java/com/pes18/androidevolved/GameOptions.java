package com.pes18.androidevolved;

import android.content.Context;
import android.content.SharedPreferences;
import java.util.List;

/** Lo que se elige en el lanzador, y como llega al juego: --clave=valor en la linea de ordenes de libmain. */
final class GameOptions {
    static final String LANGUAGE = "language", RESOLUTION = "resolution", FPS = "fps", ASPECT = "aspect", MSAA = "msaa",
            SHOW_FPS = "show_fps", CORES = "cores", LOG = "log";

    static final class Option {
        final String key, title, def; final String[] values, labels;
        Option(String key, String title, String def, String[] values, String[] labels) { this.key = key; this.title = title; this.def = def; this.values = values; this.labels = labels; }
        String label(String v) { for (int i = 0; i < values.length; i++) if (values[i].equals(v)) return labels[i]; return labels[0]; }
    }
    static final Option[] ALL = {
        new Option(LANGUAGE, "Idioma", "auto", new String[] {"auto", "mex", "eng", "ger", "fra", "ita"},
                new String[] {"Automático", "Español latino · con el mod", "Inglés", "Alemán", "Francés", "Italiano"}),
        new Option(RESOLUTION, "Resolución", "auto", new String[] {"auto", "480p", "720p", "1080p"},
                new String[] {"Automática", "480p · más rápido", "720p · la original", "1080p · más nítido"}),
        new Option(FPS, "Límite de FPS", "60", new String[] {"60", "30"}, new String[] {"60 FPS", "30 FPS · menos calor"}),
        new Option(ASPECT, "Imagen", "fit", new String[] {"fit", "stretch"}, new String[] {"16:9 original", "Toda la pantalla"}),
        new Option(MSAA, "Suavizado de bordes", "1", new String[] {"1", "2", "4"}, new String[] {"Desactivado", "MSAA 2x", "MSAA 4x"}),
        new Option(CORES, "Núcleos rápidos", "true", new String[] {"true", "false"}, new String[] {"Solo los rápidos", "Los que decida Android"}),
        new Option(SHOW_FPS, "Contador de FPS", "false", new String[] {"false", "true"}, new String[] {"Oculto", "Visible"}),
        new Option(LOG, "Registro", "info", new String[] {"info", "debug", "off"}, new String[] {"Normal", "Detallado", "Desactivado"}),
    };

    private GameOptions() {}
    static SharedPreferences prefs(Context c) { return c.getSharedPreferences("pes18", Context.MODE_MULTI_PROCESS); }
    static String get(Context c, String key) {
        for (Option o : ALL) if (o.key.equals(key)) {
            String v = prefs(c).getString(key, o.def);
            for (String x : o.values) if (x.equals(v)) return v;
            return o.def;
        }
        return "";
    }
    static void set(Context c, String key, String value) { prefs(c).edit().putString(key, value).commit(); }

    static String resolution(Context c) {
        String r = get(c, RESOLUTION);
        return r.equals("auto") ? GpuProfile.of(c).resolution : r;
    }
    /** El codigo de tres letras del idioma. El español latino solo existe si el mod que lo trae esta puesto. */
    static String language(Context c) {
        String l = get(c, LANGUAGE);
        if (l.equals("auto") || l.equals("mex")) return GameFiles.hasArchive(c, "dt20_mex_x36.cpk") ? "mex" : "eng";
        return l;
    }
    static void arguments(Context c, List<String> args) {
        // El juego decide su idioma con el de la consola y, para el español, con el pais (71: Mexico).
        String l = language(c);
        args.add("--language=" + (l.equals("mex") ? "Spanish" : l.equals("ger") ? "German" : l.equals("fra") ? "French" : l.equals("ita") ? "Italian" : "English"));
        if (l.equals("mex")) args.add("--user_country=71");
        args.add("--renut_resolution=" + resolution(c));
        args.add("--frame_cap=" + get(c, FPS));
        args.add("--msaa_level=" + get(c, MSAA));
        args.add("--pes18_present_stretch=" + get(c, ASPECT).equals("stretch"));
        args.add("--pes18_android_big_cores=" + get(c, CORES));
        String log = get(c, LOG);
        args.add("--log_level=" + log);
    }
}
