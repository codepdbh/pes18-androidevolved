package com.pes18.androidevolved;

import android.app.Activity;
import android.app.AlertDialog;
import android.graphics.Color;
import android.os.Environment;
import android.view.View;
import android.view.ViewGroup;
import android.widget.*;
import java.io.File;
import java.util.*;
import java.util.function.Consumer;

/** Elegir una carpeta de la memoria del telefono o de la tarjeta por su ruta real: el juego lee los archivos donde estan. */
final class FolderPicker {
    private final Activity activity; private final Consumer<File> done; private final boolean game;
    private File current; private final List<File> rows = new ArrayList<>();
    private AlertDialog dialog; private TextView path, hint; private ArrayAdapter<File> adapter;

    FolderPicker(Activity activity, boolean game, File start, Consumer<File> done) {
        this.activity = activity; this.game = game; this.done = done;
        current = start; while (current != null && !current.isDirectory()) current = current.getParentFile();
        if (current == null || !current.canRead()) current = Environment.getExternalStorageDirectory();
    }
    void show() {
        LinearLayout box = new LinearLayout(activity); box.setOrientation(LinearLayout.VERTICAL); box.setPadding(dp(20), dp(8), dp(20), 0);
        path = text(14, 0xFFFF8A80); hint = text(13, 0xB3FFFFFF); box.addView(path); box.addView(hint);
        ListView list = new ListView(activity);
        adapter = new ArrayAdapter<File>(activity, 0, rows) {
            @Override public View getView(int i, View old, ViewGroup parent) {
                TextView t = old instanceof TextView ? (TextView) old : text(16, Color.WHITE);
                t.setPadding(dp(6), dp(11), dp(6), dp(11));
                File f = rows.get(i);
                t.setText(f.equals(current.getParentFile()) ? "↑  Subir un nivel" : (i < roots().size() && isTop() ? "💾  " + label(f) : "📁  " + f.getName())
                        + (game && GameFiles.dataRoot(f) != null ? "   ✓ juego" : ""));
                return t;
            }
        };
        list.setAdapter(adapter); list.setOnItemClickListener((p, v, i, id) -> { current = rows.get(i); refresh(); });
        box.addView(list, new LinearLayout.LayoutParams(-1, 0, 1f));
        dialog = new AlertDialog.Builder(activity).setTitle(game ? "Carpeta del juego" : "Carpeta de mods").setView(box)
                .setPositiveButton("Usar esta carpeta", (d, w) -> done.accept(current)).setNegativeButton("Cancelar", null).create();
        dialog.show();
        dialog.getWindow().setLayout(-1, -1);
        refresh();
    }
    private boolean isTop() { for (File r : roots()) if (r.equals(current)) return true; return false; }
    private List<File> roots() {
        List<File> out = new ArrayList<>(); out.add(Environment.getExternalStorageDirectory());
        for (File f : activity.getExternalFilesDirs(null)) {      // la raiz de cada tarjeta: antes de /Android/data
            if (f == null) continue; int cut = f.getAbsolutePath().indexOf("/Android/");
            if (cut > 0) { File r = new File(f.getAbsolutePath().substring(0, cut)); if (!out.contains(r)) out.add(r); }
        }
        return out;
    }
    private String label(File f) { return f.equals(Environment.getExternalStorageDirectory()) ? "Memoria interna" : "Tarjeta SD (" + f.getName() + ")"; }
    private void refresh() {
        rows.clear();
        boolean top = isTop();
        if (top) { for (File r : roots()) rows.add(r); rows.remove(current); rows.add(0, current); }
        else if (current.getParentFile() != null) rows.add(current.getParentFile());
        File[] dirs = current.listFiles(f -> f.isDirectory() && !f.isHidden());
        if (dirs != null) { Arrays.sort(dirs, Comparator.comparing(f -> f.getName().toLowerCase(Locale.ROOT))); Collections.addAll(rows, dirs); }
        path.setText(GameFiles.shortPath(current));
        boolean ok = !game || GameFiles.dataRoot(current) != null;
        hint.setText(game ? (ok ? "Aquí está default.xex: es la carpeta del juego." : "Entra en la carpeta que tiene default.xex y los archivos dt….cpk.")
                : "Cada mod va en su propia carpeta, con sus archivos .cpk dentro.");
        dialog.getButton(AlertDialog.BUTTON_POSITIVE).setEnabled(ok);
        adapter.notifyDataSetChanged();
    }
    private TextView text(int sp, int color) { TextView t = new TextView(activity); t.setTextSize(sp); t.setTextColor(color); return t; }
    private int dp(int v) { return Math.round(v * activity.getResources().getDisplayMetrics().density); }
}
