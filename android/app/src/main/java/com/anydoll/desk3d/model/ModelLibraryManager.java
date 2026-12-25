package com.anydoll.desk3d.model;

import android.content.Context;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.nio.charset.Charset;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * Manages the user's imported 3D character library (.vrm, .glb, .pmx, .pack, .zip)
 * and persists active model + rendering preferences shared between Preview Activity and Live Wallpaper.
 */
public final class ModelLibraryManager {
    private static final String TAG = "AnyDollLib";
    public static final String PREFS_NAME = "anydoll_desk3d_prefs";
    public static final String KEY_ACTIVE_ID = "active_model_id";
    public static final String KEY_MODELS_JSON = "models_json";
    public static final String KEY_BG_THEME = "bg_theme";
    public static final String KEY_SHOW_FLOOR = "show_floor";
    public static final String KEY_SHOW_OUTLINE = "show_outline";
    public static final String KEY_PHYSICS = "physics_on";
    public static final String KEY_AUTO_BLINK = "auto_blink";
    public static final String KEY_LOOK_AT = "look_at";
    public static final String KEY_GYRO = "gyro_on";
    public static final String KEY_FPS_CAP = "fps_cap";
    public static final String KEY_PRESET = "cam_preset";
    public static final String KEY_CONFIG_REV = "config_rev";

    public static final String BUILTIN_DEMO_ID = "builtin_demo";

    public static final class ModelEntry {
        public static final String TYPE_DEMO = "DEMO";
        public static final String TYPE_GLB_VRM = "GLB_VRM";
        public static final String TYPE_PMX = "PMX";
        public static final String TYPE_ROBIN = "ROBIN";

        public final String id;
        public final String name;
        public final String type;
        public final String mainPath;
        public final String auxPath;   /* look.side for Robin packs */
        public final String dirPath;

        public ModelEntry(String id, String name, String type, String mainPath, String auxPath, String dirPath) {
            this.id = id;
            this.name = name;
            this.type = type;
            this.mainPath = mainPath;
            this.auxPath = auxPath;
            this.dirPath = dirPath;
        }

        public JSONObject toJson() throws Exception {
            JSONObject o = new JSONObject();
            o.put("id", id);
            o.put("name", name);
            o.put("type", type);
            o.put("mainPath", mainPath != null ? mainPath : "");
            o.put("auxPath", auxPath != null ? auxPath : "");
            o.put("dirPath", dirPath != null ? dirPath : "");
            return o;
        }

        public static ModelEntry fromJson(JSONObject o) {
            return new ModelEntry(
                    o.optString("id", BUILTIN_DEMO_ID),
                    o.optString("name", "Avatar"),
                    o.optString("type", TYPE_DEMO),
                    o.optString("mainPath", ""),
                    o.optString("auxPath", ""),
                    o.optString("dirPath", "")
            );
        }
    }

    public static final class RenderOptions {
        public int bgTheme = 0;        /* 0=深空蓝, 1=浅色棚, 2=樱夜紫, 3=透明 */
        public boolean showFloor = true;
        public boolean showOutline = true;
        public boolean physicsOn = true;
        public boolean autoBlink = true;
        public boolean lookAt = true;
        public boolean gyroOn = true;
        public int fpsCap = 60;
        public int camPreset = 0;
    }

    public static SharedPreferences prefs(Context ctx) {
        return ctx.getApplicationContext().getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
    }

    public static RenderOptions loadOptions(Context ctx) {
        SharedPreferences p = prefs(ctx);
        RenderOptions o = new RenderOptions();
        o.bgTheme = p.getInt(KEY_BG_THEME, 0);
        o.showFloor = p.getBoolean(KEY_SHOW_FLOOR, true);
        o.showOutline = p.getBoolean(KEY_SHOW_OUTLINE, true);
        o.physicsOn = p.getBoolean(KEY_PHYSICS, true);
        o.autoBlink = p.getBoolean(KEY_AUTO_BLINK, true);
        o.lookAt = p.getBoolean(KEY_LOOK_AT, true);
        o.gyroOn = p.getBoolean(KEY_GYRO, true);
        o.fpsCap = p.getInt(KEY_FPS_CAP, 60);
        o.camPreset = p.getInt(KEY_PRESET, 0);
        return o;
    }

    public static void saveOptions(Context ctx, RenderOptions o) {
        SharedPreferences p = prefs(ctx);
        p.edit()
                .putInt(KEY_BG_THEME, o.bgTheme)
                .putBoolean(KEY_SHOW_FLOOR, o.showFloor)
                .putBoolean(KEY_SHOW_OUTLINE, o.showOutline)
                .putBoolean(KEY_PHYSICS, o.physicsOn)
                .putBoolean(KEY_AUTO_BLINK, o.autoBlink)
                .putBoolean(KEY_LOOK_AT, o.lookAt)
                .putBoolean(KEY_GYRO, o.gyroOn)
                .putInt(KEY_FPS_CAP, o.fpsCap)
                .putInt(KEY_PRESET, o.camPreset)
                .putInt(KEY_CONFIG_REV, p.getInt(KEY_CONFIG_REV, 0) + 1)
                .apply();
    }

    public static ModelEntry builtinDemo() {
        return new ModelEntry(BUILTIN_DEMO_ID, "Aether-Chan (内置测试角色)", ModelEntry.TYPE_DEMO, "", "", "");
    }

    public static List<ModelEntry> listModels(Context ctx) {
        List<ModelEntry> list = new ArrayList<>();
        list.add(builtinDemo());
        String raw = prefs(ctx).getString(KEY_MODELS_JSON, "[]");
        try {
            JSONArray arr = new JSONArray(raw);
            for (int i = 0; i < arr.length(); i++) {
                ModelEntry e = ModelEntry.fromJson(arr.getJSONObject(i));
                if (!e.mainPath.isEmpty() && new File(e.mainPath).isFile()) {
                    list.add(e);
                }
            }
        } catch (Throwable t) {
            Log.e(TAG, "Failed parsing models JSON", t);
        }
        return list;
    }

    private static void saveImportedModels(Context ctx, List<ModelEntry> all) {
        JSONArray arr = new JSONArray();
        for (ModelEntry e : all) {
            if (BUILTIN_DEMO_ID.equals(e.id)) continue;
            try { arr.put(e.toJson()); } catch (Throwable ignored) {}
        }
        SharedPreferences p = prefs(ctx);
        p.edit()
                .putString(KEY_MODELS_JSON, arr.toString())
                .putInt(KEY_CONFIG_REV, p.getInt(KEY_CONFIG_REV, 0) + 1)
                .apply();
    }

    public static ModelEntry getActiveModel(Context ctx) {
        String id = prefs(ctx).getString(KEY_ACTIVE_ID, BUILTIN_DEMO_ID);
        for (ModelEntry e : listModels(ctx)) {
            if (e.id.equals(id)) return e;
        }
        return builtinDemo();
    }

    public static void setActiveModel(Context ctx, String id) {
        SharedPreferences p = prefs(ctx);
        p.edit()
                .putString(KEY_ACTIVE_ID, id)
                .putInt(KEY_CONFIG_REV, p.getInt(KEY_CONFIG_REV, 0) + 1)
                .apply();
    }

    public static void deleteModel(Context ctx, String id) {
        if (BUILTIN_DEMO_ID.equals(id)) return;
        List<ModelEntry> list = listModels(ctx);
        List<ModelEntry> keep = new ArrayList<>();
        for (ModelEntry e : list) {
            if (e.id.equals(id)) {
                if (e.dirPath != null && !e.dirPath.isEmpty()) deleteRecursive(new File(e.dirPath));
            } else {
                keep.add(e);
            }
        }
        saveImportedModels(ctx, keep);
        if (id.equals(prefs(ctx).getString(KEY_ACTIVE_ID, ""))) {
            setActiveModel(ctx, BUILTIN_DEMO_ID);
        }
    }

    public static final class ImportResult {
        public final ModelEntry entry;
        public final String error;
        public ImportResult(ModelEntry entry, String error) { this.entry = entry; this.error = error; }
    }

    /**
     * Imports ANY supported 3D model file (.vrm, .glb, .pmx, .pack, or .zip bundle) from Android SAF Uri.
     */
    public static ImportResult importFromUri(Context ctx, Uri uri) {
        String fileName = queryDisplayName(ctx, uri);
        if (fileName == null || fileName.trim().isEmpty()) fileName = "model_" + System.currentTimeMillis();
        String lower = fileName.toLowerCase(Locale.ROOT);
        String id = "m_" + System.currentTimeMillis();
        File modelDir = new File(new File(ctx.getFilesDir(), "models"), id);
        if (!modelDir.exists() && !modelDir.mkdirs()) {
            return new ImportResult(null, "无法创建模型缓存目录");
        }

        try {
            if (lower.endsWith(".zip") || lower.endsWith(".charpack")) {
                unzipSmart(ctx, uri, modelDir);
                ModelEntry detected = scanDirectoryForModel(id, stripExt(fileName), modelDir);
                if (detected == null) {
                    deleteRecursive(modelDir);
                    return new ImportResult(null, "压缩包内未找到 .vrm / .glb / .pmx / .pack 模型文件（若为 .fbx 请先用仓库 tools/fbx_to_glb.py 转换）");
                }
                registerAndActivate(ctx, detected);
                return new ImportResult(detected, null);
            } else if (lower.endsWith(".vrm") || lower.endsWith(".glb")) {
                File dst = new File(modelDir, sanitizeName(fileName));
                copyUriToFile(ctx, uri, dst);
                ModelEntry e = new ModelEntry(id, stripExt(fileName), ModelEntry.TYPE_GLB_VRM,
                        dst.getAbsolutePath(), "", modelDir.getAbsolutePath());
                registerAndActivate(ctx, e);
                return new ImportResult(e, null);
            } else if (lower.endsWith(".pmx")) {
                File dst = new File(modelDir, sanitizeName(fileName));
                copyUriToFile(ctx, uri, dst);
                ModelEntry e = new ModelEntry(id, stripExt(fileName), ModelEntry.TYPE_PMX,
                        dst.getAbsolutePath(), "", modelDir.getAbsolutePath());
                registerAndActivate(ctx, e);
                return new ImportResult(e, null);
            } else if (lower.endsWith(".pack")) {
                File dst = new File(modelDir, sanitizeName(fileName));
                copyUriToFile(ctx, uri, dst);
                ModelEntry e = new ModelEntry(id, stripExt(fileName), ModelEntry.TYPE_ROBIN,
                        dst.getAbsolutePath(), "", modelDir.getAbsolutePath());
                registerAndActivate(ctx, e);
                return new ImportResult(e, null);
            } else {
                deleteRecursive(modelDir);
                return new ImportResult(null, "暂不支持该扩展名 (" + fileName + ")，请导入 .vrm / .glb / .pmx / .pack / .zip");
            }
        } catch (Throwable t) {
            Log.e(TAG, "Import failed", t);
            deleteRecursive(modelDir);
            return new ImportResult(null, "导入失败: " + t.getMessage());
        }
    }

    public interface ProgressCallback {
        void onProgress(String msg);
    }

    /** Downloads a real high-poly .vrm / .glb model directly from a URL into the local model library. */
    public static ImportResult downloadOnlineVrm(Context ctx, String displayName, String urlStr, ProgressCallback cb) {
        String id = "web_" + System.currentTimeMillis();
        File modelDir = new File(new File(ctx.getFilesDir(), "models"), id);
        if (!modelDir.exists() && !modelDir.mkdirs()) {
            return new ImportResult(null, "无法创建模型目录");
        }
        try {
            File dst = new File(modelDir, "avatar.vrm");
            if (cb != null) cb.onProgress("正在下载 " + displayName + "...");
            downloadUrlToFile(urlStr, dst, cb, displayName);
            ModelEntry entry = new ModelEntry(id, displayName, ModelEntry.TYPE_GLB_VRM,
                    dst.getAbsolutePath(), "", modelDir.getAbsolutePath());
            registerAndActivate(ctx, entry);
            return new ImportResult(entry, null);
        } catch (Throwable t) {
            Log.e(TAG, "Online VRM download failed", t);
            deleteRecursive(modelDir);
            return new ImportResult(null, "下载失败: " + t.getMessage());
        }
    }

    /** Downloads Robin-in-C (robin.pack + look.side + 17 WebP textures) directly from user's GitHub fork. */
    public static ImportResult downloadOnlineRobinPack(Context ctx, String baseUrl, ProgressCallback cb) {
        String id = "robin_" + System.currentTimeMillis();
        File modelDir = new File(new File(ctx.getFilesDir(), "models"), id);
        File texDir = new File(modelDir, "textures");
        if (!texDir.exists() && !texDir.mkdirs()) {
            return new ImportResult(null, "无法创建模型目录");
        }
        try {
            if (!baseUrl.endsWith("/")) baseUrl = baseUrl + "/";
            if (cb != null) cb.onProgress("正在读取 Robin 资源清单...");
            File manifestFile = new File(modelDir, "manifest.json");
            downloadUrlToFile(baseUrl + "manifest.json", manifestFile, null, "");

            /* Parse texture webp filenames from manifest.json */
            byte[] mBytes = new byte[(int) manifestFile.length()];
            try (java.io.FileInputStream fis = new java.io.FileInputStream(manifestFile)) {
                int off = 0;
                while (off < mBytes.length) {
                    int r = fis.read(mBytes, off, mBytes.length - off);
                    if (r <= 0) break;
                    off += r;
                }
            }
            JSONObject root = new JSONObject(new String(mBytes, Charset.forName("UTF-8")));
            JSONObject texMap = root.optJSONObject("textures");
            List<String> webpList = new ArrayList<>();
            if (texMap != null) {
                java.util.Iterator<String> it = texMap.keys();
                while (it.hasNext()) {
                    JSONObject ti = texMap.optJSONObject(it.next());
                    if (ti != null) {
                        String wp = ti.optString("webp", "");
                        if (!wp.isEmpty()) webpList.add(wp);
                    }
                }
            }

            File lookFile = new File(modelDir, "look.side");
            if (cb != null) cb.onProgress("下载切线数据 look.side (824KB)...");
            downloadUrlToFile(baseUrl + "look.side", lookFile, null, "");

            for (int i = 0; i < webpList.size(); i++) {
                String rel = webpList.get(i);
                if (cb != null) cb.onProgress("下载贴图 (" + (i + 1) + "/" + webpList.size() + ")...");
                File out = new File(modelDir, rel);
                if (out.getParentFile() != null) out.getParentFile().mkdirs();
                downloadUrlToFile(baseUrl + rel, out, null, "");
            }

            File packFile = new File(modelDir, "robin.pack");
            if (cb != null) cb.onProgress("下载主资产包 robin.pack (67.7MB)...");
            downloadUrlToFile(baseUrl + "robin.pack", packFile, cb, "robin.pack");

            ModelEntry entry = new ModelEntry(id, "知更鸟 Robin (ZZZ 原生高精度)", ModelEntry.TYPE_ROBIN,
                    packFile.getAbsolutePath(), lookFile.getAbsolutePath(), modelDir.getAbsolutePath());
            registerAndActivate(ctx, entry);
            return new ImportResult(entry, null);
        } catch (Throwable t) {
            Log.e(TAG, "Online Robin download failed", t);
            deleteRecursive(modelDir);
            return new ImportResult(null, "下载 Robin 失败: " + t.getMessage());
        }
    }

    private static void downloadUrlToFile(String urlStr, File dst, ProgressCallback cb, String label) throws Exception {
        java.net.HttpURLConnection conn = (java.net.HttpURLConnection) new java.net.URL(urlStr).openConnection();
        conn.setConnectTimeout(15000);
        conn.setReadTimeout(30000);
        conn.setInstanceFollowRedirects(true);
        conn.setRequestProperty("User-Agent", "AnyDoll3D/1.1");
        int code = conn.getResponseCode();
        if (code != 200) {
            conn.disconnect();
            throw new Exception("HTTP " + code + " (" + urlStr + ")");
        }
        long total = conn.getContentLengthLong();
        byte[] buf = new byte[65536];
        long got = 0L;
        long lastNotify = 0L;
        try (InputStream in = new BufferedInputStream(conn.getInputStream());
             FileOutputStream out = new FileOutputStream(dst)) {
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
                got += n;
                if (cb != null && total > 0) {
                    long now = System.currentTimeMillis();
                    if (now - lastNotify > 250L) {
                        lastNotify = now;
                        int pct = (int) Math.min(100L, (got * 100L) / total);
                        cb.onProgress("正在下载 " + label + " · " + pct + "% (" + (got / 1048576) + "/" + (total / 1048576) + "MB)");
                    }
                }
            }
        } finally {
            conn.disconnect();
        }
    }

    private static void registerAndActivate(Context ctx, ModelEntry entry) {
        List<ModelEntry> list = listModels(ctx);
        list.add(entry);
        saveImportedModels(ctx, list);
        setActiveModel(ctx, entry.id);
    }

    private static ModelEntry scanDirectoryForModel(String id, String fallbackName, File root) {
        List<File> files = new ArrayList<>();
        collectFiles(root, files);
        File packFile = null, lookSide = null, vrmFile = null, glbFile = null, pmxFile = null;
        for (File f : files) {
            String n = f.getName().toLowerCase(Locale.ROOT);
            if (n.endsWith(".pack") && packFile == null) packFile = f;
            else if (n.equals("look.side") && lookSide == null) lookSide = f;
            else if (n.endsWith(".vrm") && vrmFile == null) vrmFile = f;
            else if (n.endsWith(".glb") && glbFile == null) glbFile = f;
            else if (n.endsWith(".pmx") && (pmxFile == null || f.length() > pmxFile.length())) pmxFile = f;
        }
        if (packFile != null) {
            return new ModelEntry(id, fallbackName, ModelEntry.TYPE_ROBIN,
                    packFile.getAbsolutePath(), lookSide != null ? lookSide.getAbsolutePath() : "",
                    packFile.getParentFile().getAbsolutePath());
        }
        if (vrmFile != null) {
            return new ModelEntry(id, stripExt(vrmFile.getName()), ModelEntry.TYPE_GLB_VRM,
                    vrmFile.getAbsolutePath(), "", vrmFile.getParentFile().getAbsolutePath());
        }
        if (glbFile != null) {
            return new ModelEntry(id, stripExt(glbFile.getName()), ModelEntry.TYPE_GLB_VRM,
                    glbFile.getAbsolutePath(), "", glbFile.getParentFile().getAbsolutePath());
        }
        if (pmxFile != null) {
            return new ModelEntry(id, fallbackName, ModelEntry.TYPE_PMX,
                    pmxFile.getAbsolutePath(), "", pmxFile.getParentFile().getAbsolutePath());
        }
        return null;
    }

    private static void unzipSmart(Context ctx, Uri uri, File dstDir) throws Exception {
        /* Try UTF-8 first, fallback to Shift-JIS/GBK if Japanese/Chinese MMD zip throws IllegalArgumentException */
        Charset[] charsets = {
                Charset.forName("UTF-8"),
                Charset.isSupported("Shift_JIS") ? Charset.forName("Shift_JIS") : Charset.forName("UTF-8"),
                Charset.isSupported("GBK") ? Charset.forName("GBK") : Charset.forName("UTF-8")
        };
        Exception lastErr = null;
        for (Charset cs : charsets) {
            try (InputStream raw = ctx.getContentResolver().openInputStream(uri)) {
                if (raw == null) throw new Exception("无法读取所选文件");
                unzipWithCharset(raw, dstDir, cs);
                return;
            } catch (IllegalArgumentException e) {
                lastErr = e;
                deleteContents(dstDir);
            }
        }
        if (lastErr != null) throw lastErr;
    }

    private static void unzipWithCharset(InputStream in, File dstDir, Charset cs) throws Exception {
        String canonRoot = dstDir.getCanonicalPath() + File.separator;
        byte[] buf = new byte[65536];
        try (ZipInputStream zis = new ZipInputStream(new BufferedInputStream(in), cs)) {
            ZipEntry ze;
            while ((ze = zis.getNextEntry()) != null) {
                String name = ze.getName().replace('\\', '/');
                if (name.startsWith("__MACOSX/") || name.endsWith("/.DS_Store")) continue;
                File out = new File(dstDir, name);
                if (!out.getCanonicalPath().startsWith(canonRoot)) {
                    throw new SecurityException("Zip entry outside target dir: " + name);
                }
                if (ze.isDirectory()) {
                    out.mkdirs();
                } else {
                    File parent = out.getParentFile();
                    if (parent != null && !parent.exists()) parent.mkdirs();
                    try (FileOutputStream fos = new FileOutputStream(out)) {
                        int n;
                        while ((n = zis.read(buf)) > 0) fos.write(buf, 0, n);
                    }
                }
                zis.closeEntry();
            }
        }
    }

    private static void copyUriToFile(Context ctx, Uri uri, File dst) throws Exception {
        byte[] buf = new byte[65536];
        try (InputStream in = ctx.getContentResolver().openInputStream(uri);
             FileOutputStream out = new FileOutputStream(dst)) {
            if (in == null) throw new Exception("无法打开文件流");
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        }
    }

    private static void collectFiles(File dir, List<File> out) {
        File[] list = dir.listFiles();
        if (list == null) return;
        for (File f : list) {
            if (f.isDirectory()) collectFiles(f, out);
            else out.add(f);
        }
    }

    private static String queryDisplayName(Context ctx, Uri uri) {
        try (Cursor c = ctx.getContentResolver().query(uri, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) return c.getString(0);
        } catch (Throwable ignored) {}
        String seg = uri.getLastPathSegment();
        return seg != null ? seg : "model";
    }

    private static String sanitizeName(String n) {
        return n.replace('/', '_').replace('\\', '_');
    }

    private static String stripExt(String n) {
        int d = n.lastIndexOf('.');
        return d > 0 ? n.substring(0, d) : n;
    }

    private static void deleteContents(File dir) {
        File[] list = dir.listFiles();
        if (list == null) return;
        for (File f : list) deleteRecursive(f);
    }

    private static void deleteRecursive(File f) {
        if (f.isDirectory()) deleteContents(f);
        f.delete();
    }
}
