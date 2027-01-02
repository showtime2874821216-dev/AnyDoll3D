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
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.nio.charset.Charset;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * Manages imported 3D characters (.vrm, .glb, .pmx, .pack, .zip), MMD dance motions (.vmd),
 * saved custom poses, 2K quality settings, and 1:1 Preview <-> Live Wallpaper camera/pose sync.
 */
public final class ModelLibraryManager {
    private static final String TAG = "AnyDollLib";
    /* Built-in Robin assets bundled inside the APK. */
    public static final String BUILTIN_ROBIN_ID = "robin_bundled_v1";
    private static final long BUNDLED_ROBIN_PACK_BYTES = 67701376L;
    private static final long BUNDLED_ROBIN_LOOK_BYTES = 824376L;
    private static final String BUNDLED_ROBIN_MARKER = ".robin_bundled_v1_ready";
    public static final String PREFS_NAME = "anydoll_desk3d_prefs";
    public static final String KEY_ACTIVE_ID = "active_model_id";
    public static final String KEY_MODELS_JSON = "models_json";
    public static final String KEY_VMDS_JSON = "vmds_json";
    public static final String KEY_ACTIVE_VMD_PATH = "active_vmd_path";
    public static final String KEY_BG_THEME = "bg_theme";
    public static final String KEY_SHOW_FLOOR = "show_floor";
    public static final String KEY_SHOW_OUTLINE = "show_outline";
    public static final String KEY_PHYSICS = "physics_on";
    public static final String KEY_AUTO_BLINK = "auto_blink";
    public static final String KEY_LOOK_AT = "look_at";
    public static final String KEY_GYRO = "gyro_on";
    public static final String KEY_FPS_CAP = "fps_cap";
    public static final String KEY_PRESET = "cam_preset";
    public static final String KEY_QUALITY_LEVEL = "quality_level";
    public static final String KEY_SHARPEN = "sharpen_strength";
    public static final String KEY_ACTION_PRESET = "action_preset";
    public static final String KEY_ACTION_LOOP = "action_loop";
    public static final String KEY_HAS_CUSTOM_CAM = "has_custom_cam";
    public static final String KEY_CAM_YAW = "cam_yaw";
    public static final String KEY_CAM_PITCH = "cam_pitch";
    public static final String KEY_CAM_ZOOM = "cam_zoom";
    public static final String KEY_CAM_PAN_X = "cam_pan_x";
    public static final String KEY_CAM_PAN_Y = "cam_pan_y";
    public static final String KEY_MANUAL_POSE_JSON = "manual_pose_json";
    public static final String KEY_SAVED_POSES_JSON = "saved_poses_json";
    public static final String KEY_WP_DOUBLE_TAP = "wp_double_tap_action";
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
        public final String auxPath;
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

    public static final class VmdEntry {
        public final String id;
        public final String name;
        public final String path;

        public VmdEntry(String id, String name, String path) {
            this.id = id;
            this.name = name;
            this.path = path;
        }

        public JSONObject toJson() throws Exception {
            JSONObject o = new JSONObject();
            o.put("id", id);
            o.put("name", name);
            o.put("path", path);
            return o;
        }

        public static VmdEntry fromJson(JSONObject o) {
            return new VmdEntry(o.optString("id", ""), o.optString("name", "Dance.vmd"), o.optString("path", ""));
        }
    }

    public static final class RenderOptions {
        public int bgTheme = 0;         /* 0=深空蓝, 1=浅色棚, 2=樱夜紫, 3=透明 */
        public boolean showFloor = true;
        public boolean showOutline = true;
        public boolean physicsOn = true;
        public boolean autoBlink = true;
        public boolean lookAt = true;
        public boolean gyroOn = true;
        public int fpsCap = 120;
        public int camPreset = 0;
        public int qualityLevel = 1;    /* 0=标准1080P, 1=2K锐清(1.2x+2K影+4xMSAA), 2=极致(1.45x+4K影) */
        public float sharpen = 0.72f;
        public int actionPreset = 0;
        public boolean actionLoop = false;
        public boolean hasCustomCam = false;
        public float camYaw = 0f, camPitch = 0f, camZoom = 0f, camPanX = 0f, camPanY = 0f;
        public String activeVmdPath = "";
        public String manualPoseJson = "";
        public int wpDoubleTapAction = 0; /* 0=切换下一动作, 1=切换镜头预设, 2=触发开心互动 */
        public boolean hideShoes = false;
        public boolean hideClothes = false;
        public boolean hideOuter = false;
        public boolean hideSkirt = false;
        public boolean innerBare = false;
        public boolean stockingOn = false;
        public int stockingColorIdx = 0;   /* 0=黑丝, 1=肉丝, 2=白丝, 3=灰丝, 4=咖啡, 5=紫丝 */
        public float stockingDenier = 0.42f;
        public int stockingStyle = 0;      /* 0=连裤丝袜2.0, 1=花边过膝, 2=中筒竖纹, 3=菱形渔网, 4=精梳纯棉, 5=天鹅绒, 6=针织堆堆袜, 7=丝绸吊带 */
        public float stockingLeft = 0.98f;
        public float stockingRight = 0.98f;
        public float outerPeel = 0.0f;
        public float skirtPeel = 0.0f;
        public int stockingTearPreset = 0;
        public float stockingStiffness = 0.50f;
        public float stockingToughness = 0.50f;
        public float stockingRunTendency = 1.00f;
        public float stockingTension = 1.00f;
        public float stockingAdhesion = 0.12f;
        public boolean stockingPullWrinkles = true;
        public float liquidFlow = 4.5f;           /* 单次水量 ml [0.5 .. 40] */
        public float liquidSpread = 0.032f;       /* 落点范围 m [0.008 .. 0.095] */
        public float liquidViscosity = 1.4f;      /* 液体黏度 [1.0 .. 8.0] */
        public float liquidSurfaceTension = 1.0f; /* 表面张力 [0.3 .. 1.5] */
        public float liquidAbsorption = 1.0f;     /* 浸透速度 [0.2 .. 3.0] */
        public float liquidEvaporation = 0.45f;   /* 干燥速度 [0.0 .. 3.0], 0=保持湿润 */
        public int liquidPresetIdx = 0;           /* 0=清水, 1=牛奶, 2=蜂蜜, 3=玫瑰 */
        public float liquidOpacity = 0.07f;       /* 液体不透明度 [0.0 .. 1.0] */
        public boolean liquidRain = false;        /* 持续细雨模式 */
        public boolean liquidSlowMo = false;      /* 0.25x 液体慢动作模式 */
        public float lightAzim = 28.0f;           /* 摄影棚主光方位角 [-180 .. 180] */
        public float lightElev = 32.0f;           /* 摄影棚主光仰角 [-15 .. 80] */
        public float lightTemp = 0.0f;            /* 色温: 0=日光, 0.72=暖金, -0.72=冰蓝, 2.0=霓虹 */
        public float bloomStrength = 0.18f;       /* 柔和二次元辉光 Bloom [0..1] */
        public float dofStrength = 0.0f;          /* 棚拍景深虚化 DOF [0..1] */
    }

    public static final float[][] STOCKING_PRESET_RGB = {
            {0.075f, 0.065f, 0.080f}, /* 黑丝 (线性空间纯黑暖丝光) */
            {0.93f, 0.77f, 0.69f},   /* 肉丝 */
            {0.96f, 0.95f, 0.97f},   /* 白丝 */
            {0.36f, 0.36f, 0.40f},   /* 灰丝 */
            {0.30f, 0.20f, 0.16f},   /* 咖啡 */
            {0.30f, 0.18f, 0.46f},   /* 紫丝 */
    };

    public static final float[][] LIQUID_PRESET_RGBA = {
            {1.00f, 1.00f, 1.00f, 0.08f}, /* 清水 */
            {0.99f, 0.98f, 0.95f, 0.92f}, /* 牛奶 */
            {0.95f, 0.76f, 0.34f, 0.58f}, /* 蜂蜜 */
            {0.92f, 0.36f, 0.54f, 0.48f}, /* 玫瑰 */
    };

    public static float[] stockingRgb(int idx) {
        if (idx < 0 || idx >= STOCKING_PRESET_RGB.length) idx = 0;
        return STOCKING_PRESET_RGB[idx];
    }

    public static float[] liquidRgba(int idx) {
        if (idx < 0 || idx >= LIQUID_PRESET_RGBA.length) idx = 0;
        return LIQUID_PRESET_RGBA[idx];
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
        o.fpsCap = p.getInt(KEY_FPS_CAP, 120);
        o.camPreset = p.getInt(KEY_PRESET, 0);
        o.qualityLevel = p.getInt(KEY_QUALITY_LEVEL, 1);
        o.sharpen = p.getFloat(KEY_SHARPEN, 0.72f);
        o.actionPreset = p.getInt(KEY_ACTION_PRESET, 0);
        o.actionLoop = p.getBoolean(KEY_ACTION_LOOP, false);
        o.hasCustomCam = p.getBoolean(KEY_HAS_CUSTOM_CAM, false);
        o.camYaw = p.getFloat(KEY_CAM_YAW, 0f);
        o.camPitch = p.getFloat(KEY_CAM_PITCH, 0f);
        o.camZoom = p.getFloat(KEY_CAM_ZOOM, 0f);
        o.camPanX = p.getFloat(KEY_CAM_PAN_X, 0f);
        o.camPanY = p.getFloat(KEY_CAM_PAN_Y, 0f);
        o.activeVmdPath = p.getString(KEY_ACTIVE_VMD_PATH, "");
        o.manualPoseJson = p.getString(KEY_MANUAL_POSE_JSON, "");
        o.wpDoubleTapAction = p.getInt(KEY_WP_DOUBLE_TAP, 0);
        o.hideShoes = p.getBoolean("hide_shoes", false);
        o.hideClothes = p.getBoolean("hide_clothes", false);
        o.hideOuter = p.getBoolean("hide_outer", false);
        o.hideSkirt = p.getBoolean("hide_skirt", false);
        o.innerBare = p.getBoolean("inner_bare", false);
        o.stockingOn = p.getBoolean("stocking_on", false);
        o.stockingColorIdx = p.getInt("stocking_color_idx", 0);
        o.stockingDenier = p.getFloat("stocking_denier", 0.42f);
        o.stockingStyle = p.getInt("stocking_style", 0);
        o.stockingLeft = p.getFloat("stocking_left", 0.98f);
        o.stockingRight = p.getFloat("stocking_right", 0.98f);
        o.outerPeel = 0.0f;
        o.skirtPeel = 0.0f;
        o.stockingTearPreset = p.getInt("stocking_tear_preset", 0);
        o.stockingStiffness = p.getFloat("stocking_stiffness", 0.50f);
        o.stockingToughness = p.getFloat("stocking_toughness", 0.50f);
        o.stockingRunTendency = p.getFloat("stocking_run_tendency", 1.00f);
        o.stockingTension = p.getFloat("stocking_tension", 1.00f);
        o.stockingAdhesion = p.getFloat("stocking_adhesion", 0.12f);
        o.stockingPullWrinkles = p.getBoolean("stocking_pull_wrinkles", true);
        o.liquidFlow = p.getFloat("liquid_flow", 4.5f);
        o.liquidSpread = p.getFloat("liquid_spread", 0.032f);
        o.liquidViscosity = p.getFloat("liquid_viscosity", 1.4f);
        o.liquidSurfaceTension = p.getFloat("liquid_surface_tension", 1.0f);
        o.liquidAbsorption = p.getFloat("liquid_absorption", 1.0f);
        o.liquidEvaporation = p.getFloat("liquid_evaporation", 0.45f);
        o.liquidPresetIdx = p.getInt("liquid_preset_idx", 0);
        o.liquidOpacity = p.getFloat("liquid_opacity", 0.07f);
        o.liquidRain = p.getBoolean("liquid_rain", false);
        o.liquidSlowMo = p.getBoolean("liquid_slow_mo", false);
        o.lightAzim = p.getFloat("light_azim", 28.0f);
        o.lightElev = p.getFloat("light_elev", 32.0f);
        o.lightTemp = p.getFloat("light_temp", 0.0f);
        o.bloomStrength = p.getFloat("bloom_strength", 0.18f);
        o.dofStrength = p.getFloat("dof_strength", 0.0f);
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
                .putInt(KEY_QUALITY_LEVEL, o.qualityLevel)
                .putFloat(KEY_SHARPEN, o.sharpen)
                .putInt(KEY_ACTION_PRESET, o.actionPreset)
                .putBoolean(KEY_ACTION_LOOP, o.actionLoop)
                .putBoolean(KEY_HAS_CUSTOM_CAM, o.hasCustomCam)
                .putFloat(KEY_CAM_YAW, o.camYaw)
                .putFloat(KEY_CAM_PITCH, o.camPitch)
                .putFloat(KEY_CAM_ZOOM, o.camZoom)
                .putFloat(KEY_CAM_PAN_X, o.camPanX)
                .putFloat(KEY_CAM_PAN_Y, o.camPanY)
                .putString(KEY_ACTIVE_VMD_PATH, o.activeVmdPath != null ? o.activeVmdPath : "")
                .putString(KEY_MANUAL_POSE_JSON, o.manualPoseJson != null ? o.manualPoseJson : "")
                .putInt(KEY_WP_DOUBLE_TAP, o.wpDoubleTapAction)
                .putBoolean("hide_shoes", o.hideShoes)
                .putBoolean("hide_clothes", o.hideClothes)
                .putBoolean("hide_outer", o.hideOuter)
                .putBoolean("hide_skirt", o.hideSkirt)
                .putBoolean("inner_bare", o.innerBare)
                .putBoolean("stocking_on", o.stockingOn)
                .putInt("stocking_color_idx", o.stockingColorIdx)
                .putFloat("stocking_denier", o.stockingDenier)
                .putInt("stocking_style", o.stockingStyle)
                .putFloat("stocking_left", o.stockingLeft)
                .putFloat("stocking_right", o.stockingRight)
                .putFloat("outer_peel", o.outerPeel)
                .putFloat("skirt_peel", o.skirtPeel)
                .putInt("stocking_tear_preset", o.stockingTearPreset)
                .putFloat("stocking_stiffness", o.stockingStiffness)
                .putFloat("stocking_toughness", o.stockingToughness)
                .putFloat("stocking_run_tendency", o.stockingRunTendency)
                .putFloat("stocking_tension", o.stockingTension)
                .putFloat("stocking_adhesion", o.stockingAdhesion)
                .putBoolean("stocking_pull_wrinkles", o.stockingPullWrinkles)
                .putFloat("liquid_flow", o.liquidFlow)
                .putFloat("liquid_spread", o.liquidSpread)
                .putFloat("liquid_viscosity", o.liquidViscosity)
                .putFloat("liquid_surface_tension", o.liquidSurfaceTension)
                .putFloat("liquid_absorption", o.liquidAbsorption)
                .putFloat("liquid_evaporation", o.liquidEvaporation)
                .putInt("liquid_preset_idx", o.liquidPresetIdx)
                .putFloat("liquid_opacity", o.liquidOpacity)
                .putBoolean("liquid_rain", o.liquidRain)
                .putBoolean("liquid_slow_mo", o.liquidSlowMo)
                .putFloat("light_azim", o.lightAzim)
                .putFloat("light_elev", o.lightElev)
                .putFloat("light_temp", o.lightTemp)
                .putFloat("bloom_strength", o.bloomStrength)
                .putFloat("dof_strength", o.dofStrength)
                .putInt(KEY_CONFIG_REV, p.getInt(KEY_CONFIG_REV, 0) + 1)
                .apply();
    }

    public static String ensureRobinMotionLib(Context ctx) {
        File out = new File(ctx.getFilesDir(), "robin_motions_v1.umo");
        if (out.isFile() && out.length() > 1024) return out.getAbsolutePath();
        try (InputStream in = ctx.getAssets().open("robin_motions.umo");
             FileOutputStream fos = new FileOutputStream(out)) {
            byte[] buf = new byte[16384];
            int n;
            while ((n = in.read(buf)) > 0) fos.write(buf, 0, n);
            return out.getAbsolutePath();
        } catch (Throwable t) {
            Log.w(TAG, "Failed extracting robin_motions.umo: " + t.getMessage());
            return "";
        }
    }

    public static ModelEntry ensureMaterialized(Context ctx, ModelEntry e) {
        if (e != null && ModelEntry.TYPE_ROBIN.equals(e.type)) {
            if (BUILTIN_ROBIN_ID.equals(e.id)) ensureBuiltinRobin(ctx);
        }
        return e;
    }

    /** One-time extraction of the 72MB built-in Robin model from APK assets to filesDir. */
    public static synchronized void ensureBuiltinRobin(Context ctx) {
        if (ctx == null) return;
        File dir = new File(new File(ctx.getFilesDir(), "models"), BUILTIN_ROBIN_ID);
        File pack = new File(dir, "robin.pack");
        File look = new File(dir, "look.side");
        File marker = new File(dir, BUNDLED_ROBIN_MARKER);
        if (marker.isFile() && pack.length() == BUNDLED_ROBIN_PACK_BYTES && look.length() == BUNDLED_ROBIN_LOOK_BYTES) return;
        try {
            if (!dir.isDirectory() && !dir.mkdirs()) throw new Exception("cannot create " + dir);
            File texDir = new File(dir, "textures");
            if (!texDir.isDirectory() && !texDir.mkdirs()) throw new Exception("cannot create " + texDir);
            copyAssetFile(ctx, "robin_builtin/robin.pack", pack);
            copyAssetFile(ctx, "robin_builtin/look.side", look);
            String[] names = ctx.getAssets().list("robin_builtin/textures");
            if (names == null) throw new Exception("asset list failed");
            int copied = 0;
            for (String n : names) {
                if (n == null || !n.toLowerCase(Locale.ROOT).endsWith(".webp")) continue;
                copyAssetFile(ctx, "robin_builtin/textures/" + n, new File(texDir, n));
                copied++;
            }
            if (copied != 17) throw new Exception("bundled textures=" + copied + " expected 17");
            if (pack.length() != BUNDLED_ROBIN_PACK_BYTES || look.length() != BUNDLED_ROBIN_LOOK_BYTES)
                throw new Exception("bundled pack size mismatch: " + pack.length() + "/" + look.length());
            FileOutputStream mf = new FileOutputStream(marker); try { mf.write(1); } finally { mf.close(); }
            Log.i(TAG, "Bundled Robin ready: pack=" + pack.length() + " textures=" + copied);
        } catch (Throwable t) {
            Log.e(TAG, "Bundled Robin extraction failed", t);
        }
    }

    private static void copyAssetFile(Context ctx, String assetPath, File out) throws Exception {
        File tmp = new File(out.getAbsolutePath() + ".tmp");
        try (InputStream in = ctx.getAssets().open(assetPath);
             FileOutputStream fos = new FileOutputStream(tmp)) {
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) fos.write(buf, 0, n);
        }
        if (out.exists() && !out.delete()) throw new Exception("cannot replace " + out);
        if (!tmp.renameTo(out)) throw new Exception("cannot move " + tmp + " -> " + out);
    }

    public static ModelEntry builtinDemo() {
        return new ModelEntry(BUILTIN_DEMO_ID, "Aether-Chan (内置测试角色)", ModelEntry.TYPE_DEMO, "", "", "");
    }

    public static ModelEntry builtinRobin(Context ctx) {
        File dir = new File(new File(ctx.getFilesDir(), "models"), BUILTIN_ROBIN_ID);
        return new ModelEntry(BUILTIN_ROBIN_ID, "Robin 1.51 (内置模型)", ModelEntry.TYPE_ROBIN,
                new File(dir, "robin.pack").getAbsolutePath(), new File(dir, "look.side").getAbsolutePath(),
                dir.getAbsolutePath());
    }

    public static List<ModelEntry> listModels(Context ctx) {
        List<ModelEntry> list = new ArrayList<>();
        /* The bundled Robin is always present and supersedes old robin_<timestamp> downloads. */
        list.add(builtinRobin(ctx));
        boolean hasRobin = true;
        String raw = prefs(ctx).getString(KEY_MODELS_JSON, "[]");
        try {
            JSONArray arr = new JSONArray(raw);
            for (int i = 0; i < arr.length(); i++) {
                ModelEntry e = ModelEntry.fromJson(arr.getJSONObject(i));
                if (!e.mainPath.isEmpty() && new File(e.mainPath).isFile()) {
                    if (BUILTIN_ROBIN_ID.equals(e.id)) continue;
                    /* Old downloaded Robin dirs stay on disk but are no longer listed: the
                     * bundled copy is authoritative and avoids loading stale model assets. */
                    if (ModelEntry.TYPE_ROBIN.equals(e.type)) continue;
                    list.add(e);
                }
            }
        } catch (Throwable t) {
            Log.e(TAG, "Failed parsing models JSON", t);
        }
        if (!hasRobin) {
            list.add(builtinDemo());
        }
        return list;
    }

    public static List<VmdEntry> listVmds(Context ctx) {
        List<VmdEntry> list = new ArrayList<>();
        String raw = prefs(ctx).getString(KEY_VMDS_JSON, "[]");
        try {
            JSONArray arr = new JSONArray(raw);
            for (int i = 0; i < arr.length(); i++) {
                VmdEntry e = VmdEntry.fromJson(arr.getJSONObject(i));
                if (!e.path.isEmpty() && new File(e.path).isFile()) list.add(e);
            }
        } catch (Throwable ignored) {}
        return list;
    }

    public static void addVmdEntry(Context ctx, VmdEntry vmd) {
        List<VmdEntry> list = listVmds(ctx);
        list.add(vmd);
        JSONArray arr = new JSONArray();
        for (VmdEntry e : list) {
            try { arr.put(e.toJson()); } catch (Throwable ignored) {}
        }
        SharedPreferences p = prefs(ctx);
        p.edit()
                .putString(KEY_VMDS_JSON, arr.toString())
                .putString(KEY_ACTIVE_VMD_PATH, vmd.path)
                .putInt(KEY_CONFIG_REV, p.getInt(KEY_CONFIG_REV, 0) + 1)
                .apply();
    }

    public static void saveNamedPose(Context ctx, String poseName, String poseJson) {
        try {
            JSONArray arr = new JSONArray(prefs(ctx).getString(KEY_SAVED_POSES_JSON, "[]"));
            JSONObject o = new JSONObject();
            o.put("name", poseName);
            o.put("pose", poseJson);
            arr.put(o);
            prefs(ctx).edit().putString(KEY_SAVED_POSES_JSON, arr.toString()).apply();
        } catch (Throwable ignored) {}
    }

    public static List<String[]> listSavedPoses(Context ctx) {
        List<String[]> out = new ArrayList<>();
        try {
            JSONArray arr = new JSONArray(prefs(ctx).getString(KEY_SAVED_POSES_JSON, "[]"));
            for (int i = 0; i < arr.length(); i++) {
                JSONObject o = arr.getJSONObject(i);
                out.add(new String[]{ o.optString("name", "姿态 " + (i + 1)), o.optString("pose", "") });
            }
        } catch (Throwable ignored) {}
        return out;
    }

    private static void saveImportedModels(Context ctx, List<ModelEntry> all) {
        JSONArray arr = new JSONArray();
        for (ModelEntry e : all) {
            if (BUILTIN_DEMO_ID.equals(e.id) || BUILTIN_ROBIN_ID.equals(e.id)) continue;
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
        List<ModelEntry> models = listModels(ctx);
        ModelEntry robin = null;
        for (ModelEntry e : models) {
            if (e.id.equals(id)) return e;
            if (ModelEntry.TYPE_ROBIN.equals(e.type) && robin == null) robin = e;
        }
        return robin != null ? robin : builtinDemo();
    }

    public static void setActiveModel(Context ctx, String id) {
        SharedPreferences p = prefs(ctx);
        p.edit()
                .putString(KEY_ACTIVE_ID, id)
                .putBoolean(KEY_HAS_CUSTOM_CAM, false)
                .putInt(KEY_CONFIG_REV, p.getInt(KEY_CONFIG_REV, 0) + 1)
                .apply();
    }

    public static void deleteModel(Context ctx, String id) {
        if (BUILTIN_DEMO_ID.equals(id) || BUILTIN_ROBIN_ID.equals(id)) return;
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
        public final VmdEntry vmdEntry;
        public final String error;

        public ImportResult(ModelEntry entry, String error) {
            this.entry = entry;
            this.vmdEntry = null;
            this.error = error;
        }

        public ImportResult(ModelEntry entry, VmdEntry vmdEntry, String error) {
            this.entry = entry;
            this.vmdEntry = vmdEntry;
            this.error = error;
        }
    }

    /**
     * Imports ANY supported 3D model (.vrm, .glb, .pmx, .pack, .zip) OR MMD dance motion (.vmd) from SAF Uri.
     */
    public static ImportResult importFromUri(Context ctx, Uri uri) {
        String fileName = queryDisplayName(ctx, uri);
        if (fileName == null || fileName.trim().isEmpty()) fileName = "file_" + System.currentTimeMillis();
        String lower = fileName.toLowerCase(Locale.ROOT);

        if (lower.endsWith(".vmd")) {
            return importVmdFromUri(ctx, uri, fileName);
        }

        String id = "m_" + System.currentTimeMillis();
        File modelDir = new File(new File(ctx.getFilesDir(), "models"), id);
        if (!modelDir.exists() && !modelDir.mkdirs()) {
            return new ImportResult(null, "无法创建模型缓存目录");
        }

        try {
            if (lower.endsWith(".zip") || lower.endsWith(".charpack")) {
                unzipSmart(ctx, uri, modelDir);
                return finalizeExtractedDir(ctx, id, stripExt(fileName), modelDir);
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
                return new ImportResult(null, "暂不支持该扩展名 (" + fileName + ")，支持 .vrm / .glb / .pmx / .vmd / .pack / .zip");
            }
        } catch (Throwable t) {
            Log.e(TAG, "Import failed", t);
            deleteRecursive(modelDir);
            return new ImportResult(null, "导入失败: " + t.getMessage());
        }
    }

    private static ImportResult importVmdFromUri(Context ctx, Uri uri, String fileName) {
        String id = "vmd_" + System.currentTimeMillis();
        File vmdDir = new File(ctx.getFilesDir(), "vmds");
        if (!vmdDir.exists()) vmdDir.mkdirs();
        File dst = new File(vmdDir, id + "_" + sanitizeName(fileName));
        try {
            copyUriToFile(ctx, uri, dst);
            VmdEntry v = new VmdEntry(id, stripExt(fileName), dst.getAbsolutePath());
            addVmdEntry(ctx, v);
            return new ImportResult(null, v, null);
        } catch (Throwable t) {
            dst.delete();
            return new ImportResult(null, "导入 VMD 失败: " + t.getMessage());
        }
    }

    /**
     * Imports an entire model folder (via ACTION_OPEN_DOCUMENT_TREE), recursively copying
     * .pmx/.vrm/.glb/.pack AND all texture/sphere/toon subdirectories (tex/, sph/, toon/, etc.).
     */
    public static ImportResult importFromFolderUri(Context ctx, Uri treeUri) {
        if (treeUri == null) return new ImportResult(null, "未选择文件夹");
        String id = "dir_" + System.currentTimeMillis();
        File modelDir = new File(new File(ctx.getFilesDir(), "models"), id);
        if (!modelDir.exists() && !modelDir.mkdirs()) {
            return new ImportResult(null, "无法创建模型目录");
        }
        try {
            String rootDocId = android.provider.DocumentsContract.getTreeDocumentId(treeUri);
            String folderName = rootDocId;
            int slash = Math.max(folderName.lastIndexOf('/'), folderName.lastIndexOf(':'));
            if (slash >= 0 && slash + 1 < folderName.length()) folderName = folderName.substring(slash + 1);
            if (folderName.isEmpty()) folderName = "PMX_Folder";

            int copied = copyDocumentTreeRecursive(ctx, treeUri, rootDocId, modelDir, 0);
            if (copied <= 0) {
                deleteRecursive(modelDir);
                return new ImportResult(null, "所选文件夹为空或无法读取文件");
            }
            return finalizeExtractedDir(ctx, id, folderName, modelDir);
        } catch (Throwable t) {
            Log.e(TAG, "Folder import failed", t);
            deleteRecursive(modelDir);
            return new ImportResult(null, "文件夹导入失败: " + t.getMessage());
        }
    }

    private static int copyDocumentTreeRecursive(Context ctx, Uri treeUri, String parentDocId, File dstDir, int depth) {
        if (depth > 8) return 0;
        Uri childrenUri = android.provider.DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, parentDocId);
        String[] proj = new String[]{
                android.provider.DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                android.provider.DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                android.provider.DocumentsContract.Document.COLUMN_MIME_TYPE
        };
        int count = 0;
        try (Cursor c = ctx.getContentResolver().query(childrenUri, proj, null, null, null)) {
            if (c == null) return 0;
            byte[] buf = new byte[16384];
            while (c.moveToNext()) {
                String docId = c.getString(0);
                String name = c.getString(1);
                String mime = c.getString(2);
                if (docId == null || name == null || name.isEmpty() || name.startsWith(".") || name.contains("..")) continue;
                if (android.provider.DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    File sub = new File(dstDir, name);
                    if (!sub.exists()) sub.mkdirs();
                    count += copyDocumentTreeRecursive(ctx, treeUri, docId, sub, depth + 1);
                } else {
                    Uri docUri = android.provider.DocumentsContract.buildDocumentUriUsingTree(treeUri, docId);
                    File out = new File(dstDir, name);
                    try (InputStream in = ctx.getContentResolver().openInputStream(docUri);
                         FileOutputStream fos = new FileOutputStream(out)) {
                        if (in != null) {
                            int n;
                            while ((n = in.read(buf)) > 0) fos.write(buf, 0, n);
                            count++;
                        }
                    } catch (Throwable ignored) {}
                }
            }
        } catch (Throwable t) {
            Log.w(TAG, "Tree query error at depth " + depth + ": " + t.getMessage());
        }
        return count;
    }

    /**
     * Downloads ANY direct file (.vrm, .glb, .pmx, .vmd, .pack, .zip) with optional cookies/User-Agent
     * (used by both Direct API Search and WebView Model Sniffer across BOOTH/模之屋/VRoid/BowlRoll/GitHub).
     */
    public static ImportResult downloadSmartUrl(Context ctx, String urlStr, String suggestedName,
                                                String cookieHeader, String userAgent, ProgressCallback cb) {
        String fileName = suggestedName;
        if (fileName == null || fileName.trim().isEmpty()) {
            int q = urlStr.indexOf('?');
            String clean = q > 0 ? urlStr.substring(0, q) : urlStr;
            int sl = clean.lastIndexOf('/');
            fileName = sl >= 0 ? clean.substring(sl + 1) : "download.vrm";
        }
        if (fileName.isEmpty()) fileName = "download.bin";
        String lower = fileName.toLowerCase(Locale.ROOT);

        File tmpDir = new File(ctx.getCacheDir(), "dl_" + System.currentTimeMillis());
        if (!tmpDir.exists()) tmpDir.mkdirs();
        File tmpFile = new File(tmpDir, sanitizeName(fileName));

        try {
            if (cb != null) cb.onProgress("正在连接下载 " + fileName + "...");
            String resolvedName = downloadUrlToFileWithHeaders(urlStr, tmpFile, cookieHeader, userAgent, cb, fileName);
            if (resolvedName != null && !resolvedName.isEmpty()) {
                fileName = resolvedName;
                lower = fileName.toLowerCase(Locale.ROOT);
            }
            /* Sniff magic header if extension missing */
            String magicExt = sniffFileExtension(tmpFile);
            if (!lower.endsWith(".vrm") && !lower.endsWith(".glb") && !lower.endsWith(".pmx")
                    && !lower.endsWith(".vmd") && !lower.endsWith(".pack") && !lower.endsWith(".zip")) {
                if (magicExt != null) {
                    fileName = fileName + magicExt;
                    lower = fileName.toLowerCase(Locale.ROOT);
                }
            }

            if (lower.endsWith(".vmd")) {
                String id = "vmd_" + System.currentTimeMillis();
                File vmdDir = new File(ctx.getFilesDir(), "vmds");
                if (!vmdDir.exists()) vmdDir.mkdirs();
                File dst = new File(vmdDir, id + "_" + sanitizeName(fileName));
                copyFile(tmpFile, dst);
                deleteRecursive(tmpDir);
                VmdEntry v = new VmdEntry(id, stripExt(fileName), dst.getAbsolutePath());
                addVmdEntry(ctx, v);
                return new ImportResult(null, v, null);
            }

            String id = "web_" + System.currentTimeMillis();
            File modelDir = new File(new File(ctx.getFilesDir(), "models"), id);
            if (!modelDir.exists() && !modelDir.mkdirs()) {
                deleteRecursive(tmpDir);
                return new ImportResult(null, "无法创建模型目录");
            }

            if (lower.endsWith(".zip") || lower.endsWith(".charpack")) {
                if (cb != null) cb.onProgress("正在解压模型包 " + fileName + "...");
                unzipFileSmart(tmpFile, modelDir);
                deleteRecursive(tmpDir);
                return finalizeExtractedDir(ctx, id, stripExt(fileName), modelDir);
            } else if (lower.endsWith(".vrm") || lower.endsWith(".glb")) {
                File dst = new File(modelDir, sanitizeName(fileName));
                copyFile(tmpFile, dst);
                deleteRecursive(tmpDir);
                ModelEntry e = new ModelEntry(id, stripExt(fileName), ModelEntry.TYPE_GLB_VRM,
                        dst.getAbsolutePath(), "", modelDir.getAbsolutePath());
                registerAndActivate(ctx, e);
                return new ImportResult(e, null);
            } else if (lower.endsWith(".pmx")) {
                File dst = new File(modelDir, sanitizeName(fileName));
                copyFile(tmpFile, dst);
                deleteRecursive(tmpDir);
                ModelEntry e = new ModelEntry(id, stripExt(fileName), ModelEntry.TYPE_PMX,
                        dst.getAbsolutePath(), "", modelDir.getAbsolutePath());
                registerAndActivate(ctx, e);
                return new ImportResult(e, null);
            } else if (lower.endsWith(".pack")) {
                File dst = new File(modelDir, sanitizeName(fileName));
                copyFile(tmpFile, dst);
                deleteRecursive(tmpDir);
                ModelEntry e = new ModelEntry(id, stripExt(fileName), ModelEntry.TYPE_ROBIN,
                        dst.getAbsolutePath(), "", modelDir.getAbsolutePath());
                registerAndActivate(ctx, e);
                return new ImportResult(e, null);
            } else {
                deleteRecursive(tmpDir);
                deleteRecursive(modelDir);
                return new ImportResult(null, "下载的文件不是支持的 3D 模型或压缩包 (" + fileName + ")");
            }
        } catch (Throwable t) {
            Log.e(TAG, "Smart download failed", t);
            deleteRecursive(tmpDir);
            return new ImportResult(null, "下载失败: " + t.getMessage());
        }
    }

    private static ImportResult finalizeExtractedDir(Context ctx, String id, String title, File modelDir) {
        ModelEntry detected = scanDirectoryForModel(id, title, modelDir);
        VmdEntry detectedVmd = scanDirectoryForVmd(ctx, modelDir);
        if (detected != null) {
            registerAndActivate(ctx, detected);
            return new ImportResult(detected, detectedVmd, null);
        }
        if (detectedVmd != null) {
            deleteRecursive(modelDir);
            return new ImportResult(null, detectedVmd, null);
        }
        deleteRecursive(modelDir);
        return new ImportResult(null, "压缩包内未找到 .vrm / .glb / .pmx / .vmd / .pack 文件");
    }

    private static VmdEntry scanDirectoryForVmd(Context ctx, File root) {
        List<File> files = new ArrayList<>();
        collectFiles(root, files);
        File best = null;
        for (File f : files) {
            if (f.getName().toLowerCase(Locale.ROOT).endsWith(".vmd")) {
                if (best == null || f.length() > best.length()) best = f;
            }
        }
        if (best == null) return null;
        try {
            String vid = "vmd_" + System.currentTimeMillis();
            File vmdDir = new File(ctx.getFilesDir(), "vmds");
            if (!vmdDir.exists()) vmdDir.mkdirs();
            File dst = new File(vmdDir, vid + "_" + sanitizeName(best.getName()));
            copyFile(best, dst);
            VmdEntry v = new VmdEntry(vid, stripExt(best.getName()), dst.getAbsolutePath());
            addVmdEntry(ctx, v);
            return v;
        } catch (Throwable t) {
            return null;
        }
    }

    private static String sniffFileExtension(File f) {
        try (FileInputStream fis = new FileInputStream(f)) {
            byte[] h = new byte[32];
            int n = fis.read(h);
            if (n >= 4 && h[0] == 'g' && h[1] == 'l' && h[2] == 'T' && h[3] == 'F') return ".vrm";
            if (n >= 4 && h[0] == 'P' && h[1] == 'K' && h[2] == 3 && h[3] == 4) return ".zip";
            if (n >= 4 && h[0] == 'P' && h[1] == 'M' && h[2] == 'X' && h[3] == ' ') return ".pmx";
            if (n >= 20 && new String(h, 0, 20, Charset.forName("ASCII")).startsWith("Vocaloid Motion Data")) return ".vmd";
        } catch (Throwable ignored) {}
        return null;
    }

    public interface ProgressCallback {
        void onProgress(String msg);
    }

    public static ImportResult downloadOnlineVrm(Context ctx, String displayName, String urlStr, ProgressCallback cb) {
        return downloadSmartUrl(ctx, urlStr, displayName + ".vrm", null, null, cb);
    }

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
            downloadUrlToFileWithHeaders(baseUrl + "manifest.json", manifestFile, null, null, null, "");

            byte[] mBytes = new byte[(int) manifestFile.length()];
            try (FileInputStream fis = new FileInputStream(manifestFile)) {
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
            downloadUrlToFileWithHeaders(baseUrl + "look.side", lookFile, null, null, null, "");

            for (int i = 0; i < webpList.size(); i++) {
                String rel = webpList.get(i);
                if (cb != null) cb.onProgress("下载贴图 (" + (i + 1) + "/" + webpList.size() + ")...");
                File out = new File(modelDir, rel);
                if (out.getParentFile() != null) out.getParentFile().mkdirs();
                downloadUrlToFileWithHeaders(baseUrl + rel, out, null, null, null, "");
            }

            File packFile = new File(modelDir, "robin.pack");
            if (cb != null) cb.onProgress("下载主资产包 robin.pack (67.7MB)...");
            downloadUrlToFileWithHeaders(baseUrl + "robin.pack", packFile, null, null, cb, "robin.pack");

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

    private static String downloadUrlToFileWithHeaders(String urlStr, File dst, String cookie, String ua,
                                                       ProgressCallback cb, String label) throws Exception {
        java.net.HttpURLConnection conn = (java.net.HttpURLConnection) new java.net.URL(urlStr).openConnection();
        conn.setConnectTimeout(15000);
        conn.setReadTimeout(45000);
        conn.setInstanceFollowRedirects(true);
        conn.setRequestProperty("User-Agent", (ua != null && !ua.isEmpty()) ? ua : "AnyDoll3D/2.0 (Android)");
        if (cookie != null && !cookie.isEmpty()) conn.setRequestProperty("Cookie", cookie);
        int code = conn.getResponseCode();
        if (code != 200) {
            conn.disconnect();
            throw new Exception("HTTP " + code + " (" + urlStr + ")");
        }
        String dispName = null;
        String cd = conn.getHeaderField("Content-Disposition");
        if (cd != null && cd.contains("filename=")) {
            int idx = cd.indexOf("filename=");
            String sub = cd.substring(idx + 9).trim();
            if (sub.startsWith("\"")) {
                int end = sub.indexOf('"', 1);
                if (end > 1) dispName = sub.substring(1, end);
            } else {
                int semi = sub.indexOf(';');
                dispName = (semi > 0 ? sub.substring(0, semi) : sub).trim();
            }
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
                if (cb != null) {
                    long now = System.currentTimeMillis();
                    if (now - lastNotify > 220L) {
                        lastNotify = now;
                        if (total > 0) {
                            int pct = (int) Math.min(100L, (got * 100L) / total);
                            cb.onProgress("下载 " + label + " · " + pct + "% (" + (got / 1048576) + "/" + (total / 1048576) + "MB)");
                        } else {
                            cb.onProgress("下载 " + label + " · " + (got / 1048576) + "MB");
                        }
                    }
                }
            }
        } finally {
            conn.disconnect();
        }
        return dispName;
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
            else if (n.endsWith(".vrm") && (vrmFile == null || f.length() > vrmFile.length())) vrmFile = f;
            else if (n.endsWith(".glb") && (glbFile == null || f.length() > glbFile.length())) glbFile = f;
            else if (n.endsWith(".pmx") && (pmxFile == null || f.length() > pmxFile.length())) pmxFile = f;
        }
        if (packFile != null) {
            return new ModelEntry(id, fallbackName, ModelEntry.TYPE_ROBIN,
                    packFile.getAbsolutePath(), lookSide != null ? lookSide.getAbsolutePath() : "",
                    packFile.getParentFile() != null ? packFile.getParentFile().getAbsolutePath() : root.getAbsolutePath());
        }
        if (vrmFile != null) {
            return new ModelEntry(id, stripExt(vrmFile.getName()), ModelEntry.TYPE_GLB_VRM,
                    vrmFile.getAbsolutePath(), "", root.getAbsolutePath());
        }
        if (glbFile != null) {
            return new ModelEntry(id, stripExt(glbFile.getName()), ModelEntry.TYPE_GLB_VRM,
                    glbFile.getAbsolutePath(), "", root.getAbsolutePath());
        }
        if (pmxFile != null) {
            return new ModelEntry(id, fallbackName, ModelEntry.TYPE_PMX,
                    pmxFile.getAbsolutePath(), "", root.getAbsolutePath());
        }
        return null;
    }

    private static void unzipSmart(Context ctx, Uri uri, File dstDir) throws Exception {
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

    private static void unzipFileSmart(File zipFile, File dstDir) throws Exception {
        Charset[] charsets = {
                Charset.forName("UTF-8"),
                Charset.isSupported("Shift_JIS") ? Charset.forName("Shift_JIS") : Charset.forName("UTF-8"),
                Charset.isSupported("GBK") ? Charset.forName("GBK") : Charset.forName("UTF-8")
        };
        Exception lastErr = null;
        for (Charset cs : charsets) {
            try (InputStream raw = new FileInputStream(zipFile)) {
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

    private static void copyFile(File src, File dst) throws Exception {
        byte[] buf = new byte[65536];
        try (InputStream in = new FileInputStream(src);
             FileOutputStream out = new FileOutputStream(dst)) {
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
        return n.replace('/', '_').replace('\\', '_').replace(':', '_');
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
