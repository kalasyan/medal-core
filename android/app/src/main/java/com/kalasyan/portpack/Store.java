package com.kalasyan.portpack;

import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.Properties;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/** A game's own state: settings and play time in state/&lt;id&gt;.properties (read again each time: the launcher and the
 *  game are two processes), the player's ROMs in roms/&lt;SHA-1&gt;, saves in saves/&lt;id&gt;/. */
final class Store {
    private static final int MAX_ROM = 32 << 20;
    private final Context context;
    final Pack.Game game;
    private final File file;
    private Properties state = new Properties();

    Store(Context c, Pack.Game g) {
        context = c;
        game = g;
        file = new File(c.getFilesDir(), "state/" + g.id + ".properties");
        reload();
    }

    void reload() {
        state = new Properties();
        try (FileInputStream in = new FileInputStream(file)) {
            state.load(in);
        } catch (IOException e) {
            // no state yet
        }
    }

    String get(String key, String def) {
        return state.getProperty(key, def);
    }

    String get(Pack.Setting s) {
        String v = state.getProperty(s.key, s.def);
        return s.values.contains(v) ? v : s.def;
    }

    int number(String key) {
        for (Pack.Setting s : game.settings)
            if (s.key.equals(key))
                return Integer.parseInt(get(s));
        return 0;
    }

    void put(String... pairs) {
        reload();
        for (int i = 0; i < pairs.length; i += 2)
            if (pairs[i + 1] == null)
                state.remove(pairs[i]);
            else
                state.setProperty(pairs[i], pairs[i + 1]);
        File tmp = new File(file.getPath() + ".new");
        file.getParentFile().mkdirs();
        try (FileOutputStream out = new FileOutputStream(tmp)) {
            state.store(out, null);
            out.getFD().sync();
        } catch (IOException e) {
            return;
        }
        tmp.renameTo(file);
    }

    /** The language asked for, or the one the player's ROMs allow. */
    String language() {
        List<String> can = canPlay();
        return can.isEmpty() || can.contains(wanted()) ? wanted() : can.get(0);
    }

    /** The languages the player's ROMs allow; empty without any. */
    List<String> canPlay() {
        List<String> can = new ArrayList<>();
        for (String l : game.languages)
            if (game.textRoms.containsKey(l) ? textRom(l) != null : mainRom() || game.textRoms.isEmpty())
                can.add(l);
        return can;
    }

    /** A ROM that is not one of a language of its own. */
    private boolean mainRom() {
        for (Pack.Version v : game.versions)
            for (String sha : v.roms.keySet())
                if (!ofText(sha) && romFile(context, sha).exists())
                    return true;
        return false;
    }

    private boolean ofText(String sha) {
        for (java.util.Map<String, String> m : game.textRoms.values())
            if (m.containsKey(sha))
                return true;
        return false;
    }

    /** The ROM a language's text comes from, as its SHA-1, or null. */
    String textRom(String language) {
        for (String sha : game.textRoms.getOrDefault(language, java.util.Collections.emptyMap()).keySet())
            if (romFile(context, sha).exists())
                return sha;
        return null;
    }

    /** "en" or "es": the one chosen, else the device's, else the game's first. */
    String wanted() {
        String l = get("language", "auto");
        if (!game.languages.contains(l))
            l = Locale.getDefault().getLanguage();
        return game.languages.contains(l) ? l : game.languages.isEmpty() ? "en" : game.languages.get(0);
    }

    static File romFile(Context c, String sha) {
        return new File(c.getFilesDir(), "roms/" + sha);
    }

    /** The version's ROM the player has added, as its SHA-1, or null. A language's own ROM is enough for that language; with
     *  another one too, that one is the game's and the language's only gives the text, unless the player began with the
     *  language's alone ("alone"): a slot only loads with the ROM it was made with. */
    String rom(Pack.Version v) {
        String own = get("alone", "");
        if (v.roms.containsKey(own) && game.textRoms.getOrDefault(language(), java.util.Collections.emptyMap()).containsKey(own) && romFile(context, own).exists())
            return own;
        for (String sha : v.roms.keySet())
            if (romFile(context, sha).exists())
                return sha;
        return null;
    }

    boolean ready() {
        for (Pack.Version v : game.versions)
            if (rom(v) != null)
                return true;
        return false;
    }

    /** The version chosen, or the first one with a ROM; null without any. */
    Pack.Version version() {
        Pack.Version first = null;
        for (Pack.Version v : game.versions)
            if (rom(v) != null) {
                if (v.id.equals(get("version", "")))
                    return v;
                if (first == null)
                    first = v;
            }
        return first;
    }

    File saves(Pack.Version v) {
        return new File(context.getFilesDir(), "saves/" + game.id + (game.versions.size() > 1 ? "-" + v.id : ""));
    }

    /** A slot of the version and language being played. */
    File state(int slot) {
        return new File(saves(version()), "states/" + language() + "/state" + slot);
    }

    /** About to be played. */
    void starts() {
        if (textRom(language()) != null && !mainRom() && !rom(version()).equals(get("alone", "")))
            put("alone", rom(version()));
    }

    /** What the game gets of its own settings: key=value lines. */
    String args() {
        StringBuilder b = new StringBuilder();
        for (Pack.Setting s : game.settings)
            if (!s.host)
                b.append(s.key).append('=').append(get(s)).append('\n');
        for (String l : game.textRoms.keySet())
            if (textRom(l) != null)
                b.append("text_rom=").append(romFile(context, textRom(l)).getPath()).append('\n');
        return b.toString();
    }

    // ---- ROMs

    static final class Import {
        String file;       // its name, as the player sees it
        Pack.Game game;    // null: not one of the pack's
        String rom;
        boolean failed;
    }

    /** Copies the file to roms/ if its SHA-1 is one of the pack's; a .zip is searched for one. */
    static Import add(Context c, Uri uri) {
        Import r = new Import();
        r.file = name(c, uri);
        try (InputStream in = c.getContentResolver().openInputStream(uri)) {
            if (in == null)
                throw new IOException();
            if (!r.file.toLowerCase(Locale.ROOT).endsWith(".zip")) {
                take(c, in, r);
                return r;
            }
            ZipInputStream zip = new ZipInputStream(in);
            for (ZipEntry e; r.game == null && (e = zip.getNextEntry()) != null; )
                if (!e.isDirectory())
                    take(c, zip, r);
        } catch (IOException | RuntimeException e) {
            r.failed = true;
        }
        return r;
    }

    private static void take(Context c, InputStream in, Import r) throws IOException {
        File tmp = new File(c.getFilesDir(), "roms/new");
        tmp.getParentFile().mkdirs();
        MessageDigest sha;
        try {
            sha = MessageDigest.getInstance("SHA-1");
        } catch (NoSuchAlgorithmException e) {
            throw new IOException(e);
        }
        try (FileOutputStream out = new FileOutputStream(tmp)) {
            byte[] b = new byte[65536];
            int total = 0;
            for (int n; (n = in.read(b)) > 0; ) {
                if ((total += n) > MAX_ROM)
                    break; // no GBA game is that big
                sha.update(b, 0, n);
                out.write(b, 0, n);
            }
        }
        StringBuilder hex = new StringBuilder();
        for (byte x : sha.digest())
            hex.append(String.format("%02x", x));
        for (Pack.Game g : Pack.get(c).games)
            for (Pack.Version v : g.versions)
                if (v.roms.containsKey(hex.toString()) && tmp.renameTo(romFile(c, hex.toString()))) {
                    r.game = g;
                    r.rom = v.roms.get(hex.toString());
                    return;
                }
        tmp.delete();
    }

    private static String name(Context c, Uri uri) {
        try (Cursor q = c.getContentResolver().query(uri, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (q != null && q.moveToFirst() && q.getString(0) != null)
                return q.getString(0);
        } catch (RuntimeException e) {
            // a provider without names
        }
        String p = uri.getLastPathSegment();
        return p == null ? "?" : p;
    }
}
