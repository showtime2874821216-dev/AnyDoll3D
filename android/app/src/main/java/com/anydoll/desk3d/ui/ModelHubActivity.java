package com.anydoll.desk3d.ui;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.text.InputType;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.Window;
import android.view.inputmethod.EditorInfo;
import android.webkit.CookieManager;
import android.webkit.URLUtil;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import com.anydoll.desk3d.R;
import com.anydoll.desk3d.model.ModelLibraryManager;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Visual Thumbnail Public 3D Model & VMD Dance Direct Downloader + Built-in WebView Sniffer (v3.0.0).
 * - Tab 1: Visual preview cards with REAL 1-click direct downloads (no login walls!).
 *          Live search automatically crawls public GitHub repository trees to resolve DIRECT raw
 *          .vrm / .glb / .pmx / .vmd file URLs with preview images so tapping "一键直装" immediately loads!
 * - Tab 2: Built-in WebView browser for browsing user's own accounts on BOOTH / VRoid Hub / BowlRoll / GitHub.
 */
public final class ModelHubActivity extends Activity {
    public static final String EXTRA_IMPORTED_TYPE = "imported_type";

    private final ExecutorService exec = Executors.newFixedThreadPool(4);

    private TextView tabDirectBtn, tabBrowserBtn, progressBanner;
    private LinearLayout directPane, browserPane, cardsContainer;
    private EditText searchInput, urlInput;
    private WebView webView;
    private ProgressBar webProgress;
    private int filterExt = 0; /* 0=全部(VRM/GLB/PMX/VMD), 1=仅VRM角色, 2=仅VMD舞蹈 */

    private static final String[][] BOOKMARKS = {
        { "VRoid Hub",      "https://hub.vroid.com/en/models?is_downloadable=1" },
        { "BOOTH VRM",      "https://booth.pm/zh-cn/browse/3D%20Models?tags%5B%5D=VRM" },
        { "BowlRoll VMD",   "https://bowlroll.net/file/index" },
        { "Open3DModel",    "https://open3dmodel.com/" },
        { "GitHub VRM",     "https://github.com/search?q=extension%3Avrm+OR+extension%3Avmd&type=repositories" }
    };

    private static final class DirectItem {
        final String title, sub, badge, downloadUrl, thumbUrl, fileName;
        final int localThumbRes;
        final boolean isRobinPack;
        DirectItem(String title, String sub, String badge, String downloadUrl, String thumbUrl,
                   int localThumbRes, String fileName, boolean isRobin) {
            this.title = title; this.sub = sub; this.badge = badge;
            this.downloadUrl = downloadUrl; this.thumbUrl = thumbUrl;
            this.localThumbRes = localThumbRes;
            this.fileName = fileName; this.isRobinPack = isRobin;
        }
    }

    @SuppressLint("SetJavaScriptEnabled")
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        getWindow().setStatusBarColor(0xFF0A0F1D);
        getWindow().setNavigationBarColor(0xFF0A0F1D);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(0xFF0A0F1D);
        root.setFitsSystemWindows(true);

        /* Header */
        LinearLayout header = new LinearLayout(this);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(dp(12), dp(12), dp(12), dp(8));
        header.setBackgroundColor(0xFF0E1629);

        TextView backBtn = makePill("← 返回", 0xFF1C2942, 0xFFEAF2FF);
        backBtn.setOnClickListener(v -> finish());
        header.addView(backBtn);

        TextView title = new TextView(this);
        title.setText("3D 模型与舞蹈直装中心");
        title.setTextColor(0xFFFFFFFF);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        title.setPadding(dp(12), 0, 0, 0);
        header.addView(title, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView urlDlBtn = makePill("直链导入", 0xFF7B3FE4, 0xFFFFFFFF);
        urlDlBtn.setOnClickListener(v -> showDirectUrlDialog());
        header.addView(urlDlBtn);
        root.addView(header);

        progressBanner = new TextView(this);
        progressBanner.setTextColor(0xFFFFFFFF);
        progressBanner.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        progressBanner.setBackgroundColor(0xFF1A4B8C);
        progressBanner.setPadding(dp(14), dp(8), dp(14), dp(8));
        progressBanner.setVisibility(View.GONE);
        root.addView(progressBanner);

        /* Tabs */
        LinearLayout tabs = new LinearLayout(this);
        tabs.setOrientation(LinearLayout.HORIZONTAL);
        tabs.setPadding(dp(12), dp(8), dp(12), dp(8));
        tabDirectBtn = makeTabButton("免登录直下 & 公开资源采集", true);
        tabBrowserBtn = makeTabButton("内置嗅探浏览器", false);
        tabDirectBtn.setOnClickListener(v -> switchTab(0));
        tabBrowserBtn.setOnClickListener(v -> switchTab(1));
        LinearLayout.LayoutParams t1 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        t1.rightMargin = dp(6);
        tabs.addView(tabDirectBtn, t1);
        tabs.addView(tabBrowserBtn, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        root.addView(tabs);

        FrameLayout host = new FrameLayout(this);
        directPane = buildDirectPane();
        browserPane = buildBrowserPane();
        browserPane.setVisibility(View.GONE);
        host.addView(directPane, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        host.addView(browserPane, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        root.addView(host, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        setContentView(root);
        populateCuratedCards();
    }

    @Override
    protected void onDestroy() {
        exec.shutdownNow();
        if (webView != null) webView.destroy();
        super.onDestroy();
    }

    @Override
    public void onBackPressed() {
        if (browserPane.getVisibility() == View.VISIBLE && webView != null && webView.canGoBack()) {
            webView.goBack();
        } else {
            super.onBackPressed();
        }
    }

    private void switchTab(int idx) {
        directPane.setVisibility(idx == 0 ? View.VISIBLE : View.GONE);
        browserPane.setVisibility(idx == 1 ? View.VISIBLE : View.GONE);
        styleTabButton(tabDirectBtn, idx == 0);
        styleTabButton(tabBrowserBtn, idx == 1);
        if (idx == 1 && webView != null && webView.getUrl() == null) {
            webView.loadUrl(BOOKMARKS[0][1]);
            urlInput.setText(BOOKMARKS[0][1]);
        }
    }

    private LinearLayout buildDirectPane() {
        LinearLayout pane = new LinearLayout(this);
        pane.setOrientation(LinearLayout.VERTICAL);
        pane.setPadding(dp(12), dp(4), dp(12), dp(12));

        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);

        searchInput = new EditText(this);
        searchInput.setHint("搜角色/舞蹈关键词 (自动解析公开直链 .vrm/.glb/.vmd)");
        searchInput.setHintTextColor(0xFF7D93B8);
        searchInput.setTextColor(0xFFFFFFFF);
        searchInput.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        searchInput.setSingleLine(true);
        searchInput.setImeOptions(EditorInfo.IME_ACTION_SEARCH);
        searchInput.setPadding(dp(12), dp(10), dp(12), dp(10));
        searchInput.setBackground(pillBg(0xFF131D33, 0xFF2B416E, dp(12)));
        searchInput.setOnEditorActionListener((v, act, ev) -> {
            if (act == EditorInfo.IME_ACTION_SEARCH || (ev != null && ev.getKeyCode() == KeyEvent.KEYCODE_ENTER)) {
                runDirectFileCrawler();
                return true;
            }
            return false;
        });
        row.addView(searchInput, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView goBtn = makePill("采集直链", 0xFF1F6FEB, 0xFFFFFFFF);
        goBtn.setOnClickListener(v -> runDirectFileCrawler());
        LinearLayout.LayoutParams gLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        gLp.leftMargin = dp(8);
        row.addView(goBtn, gLp);
        pane.addView(row);

        /* Quick filter chips */
        HorizontalScrollView fScroll = new HorizontalScrollView(this);
        fScroll.setHorizontalScrollBarEnabled(false);
        LinearLayout fRow = new LinearLayout(this);
        fRow.setOrientation(LinearLayout.HORIZONTAL);
        fRow.setPadding(0, dp(8), 0, dp(6));

        final TextView[] fChips = new TextView[3];
        String[] fNames = { "全部格式", "仅 VRM/GLB 角色", "仅 VMD 舞蹈" };
        for (int i = 0; i < 3; i++) {
            final int fi = i;
            fChips[i] = makePill(fNames[i], i == 0 ? 0xFF1F6FEB : 0xFF1C2942, 0xFFFFFFFF);
            fChips[i].setOnClickListener(v -> {
                filterExt = fi;
                for (int j = 0; j < 3; j++) {
                    fChips[j].setBackground(pillBg(j == fi ? 0xFF1F6FEB : 0xFF1C2942, 0x3366C2FF, dp(13)));
                }
                if (searchInput.getText().length() > 0) runDirectFileCrawler();
            });
            addRightMargin(fRow, fChips[i], dp(6));
        }

        /* Quick one-tap search tags */
        String[] quickTags = { "anime", "miku", "vroid", "dance" };
        for (final String tag : quickTags) {
            TextView tc = makePill("#" + tag, 0xFF28204B, 0xFFEAD9FF);
            tc.setOnClickListener(v -> {
                searchInput.setText(tag);
                runDirectFileCrawler();
            });
            addRightMargin(fRow, tc, dp(6));
        }
        fScroll.addView(fRow);
        pane.addView(fScroll);

        ScrollView scroll = new ScrollView(this);
        cardsContainer = new LinearLayout(this);
        cardsContainer.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(cardsContainer);
        pane.addView(scroll, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));
        return pane;
    }

    @SuppressLint("SetJavaScriptEnabled")
    private LinearLayout buildBrowserPane() {
        LinearLayout pane = new LinearLayout(this);
        pane.setOrientation(LinearLayout.VERTICAL);

        HorizontalScrollView bmScroll = new HorizontalScrollView(this);
        bmScroll.setHorizontalScrollBarEnabled(false);
        LinearLayout bmRow = new LinearLayout(this);
        bmRow.setOrientation(LinearLayout.HORIZONTAL);
        bmRow.setPadding(dp(10), dp(4), dp(10), dp(6));
        for (final String[] bm : BOOKMARKS) {
            TextView chip = makePill(bm[0], 0xFF1B2B4A, 0xFFFFFFFF);
            chip.setOnClickListener(v -> { webView.loadUrl(bm[1]); urlInput.setText(bm[1]); });
            addRightMargin(bmRow, chip, dp(6));
        }
        bmScroll.addView(bmRow);
        pane.addView(bmScroll);

        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.HORIZONTAL);
        bar.setGravity(Gravity.CENTER_VERTICAL);
        bar.setPadding(dp(10), 0, dp(10), dp(6));

        TextView wbBack = makePill("◀", 0xFF1C2942, 0xFFEAF2FF);
        wbBack.setOnClickListener(v -> { if (webView.canGoBack()) webView.goBack(); });
        addRightMargin(bar, wbBack, dp(6));

        urlInput = new EditText(this);
        urlInput.setHint("输入模型站网址...");
        urlInput.setTextColor(0xFFFFFFFF);
        urlInput.setHintTextColor(0xFF7D93B8);
        urlInput.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        urlInput.setSingleLine(true);
        urlInput.setImeOptions(EditorInfo.IME_ACTION_GO);
        urlInput.setPadding(dp(10), dp(7), dp(10), dp(7));
        urlInput.setBackground(pillBg(0xFF131D33, 0xFF2B416E, dp(10)));
        urlInput.setOnEditorActionListener((v, act, ev) -> {
            if (act == EditorInfo.IME_ACTION_GO || (ev != null && ev.getKeyCode() == KeyEvent.KEYCODE_ENTER)) {
                String u = urlInput.getText().toString().trim();
                if (!u.startsWith("http://") && !u.startsWith("https://")) u = "https://" + u;
                webView.loadUrl(u);
                return true;
            }
            return false;
        });
        bar.addView(urlInput, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView wbRef = makePill("↻", 0xFF1C2942, 0xFFEAF2FF);
        wbRef.setOnClickListener(v -> webView.reload());
        LinearLayout.LayoutParams rLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        rLp.leftMargin = dp(6);
        bar.addView(wbRef, rLp);
        pane.addView(bar);

        webProgress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        webProgress.setMax(100);
        webProgress.setVisibility(View.GONE);
        pane.addView(webProgress, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(3)));

        webView = new WebView(this);
        WebSettings ws = webView.getSettings();
        ws.setJavaScriptEnabled(true);
        ws.setDomStorageEnabled(true);
        ws.setDatabaseEnabled(true);
        ws.setLoadWithOverviewMode(true);
        ws.setUseWideViewPort(true);
        ws.setSupportZoom(true);
        ws.setBuiltInZoomControls(true);
        ws.setDisplayZoomControls(false);
        ws.setMixedContentMode(WebSettings.MIXED_CONTENT_COMPATIBILITY_MODE);
        CookieManager.getInstance().setAcceptCookie(true);
        CookieManager.getInstance().setAcceptThirdPartyCookies(webView, true);

        webView.setWebChromeClient(new WebChromeClient() {
            @Override public void onProgressChanged(WebView view, int p) {
                webProgress.setProgress(p);
                webProgress.setVisibility(p >= 100 ? View.GONE : View.VISIBLE);
            }
        });
        webView.setWebViewClient(new WebViewClient() {
            @Override public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest req) {
                String u = req.getUrl().toString();
                if (looksLikeDirectModelUrl(u.toLowerCase(Locale.ROOT))) {
                    startSmartDownload(u, URLUtil.guessFileName(u, null, null),
                            CookieManager.getInstance().getCookie(u), view.getSettings().getUserAgentString());
                    return true;
                }
                urlInput.setText(u);
                return false;
            }
            @Override public void onPageFinished(WebView view, String url) { urlInput.setText(url); }
        });
        webView.setDownloadListener((url, ua, cd, mime, len) ->
                startSmartDownload(url, URLUtil.guessFileName(url, cd, mime),
                        CookieManager.getInstance().getCookie(url), ua));

        pane.addView(webView, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));
        return pane;
    }

    private static boolean looksLikeDirectModelUrl(String lowerUrl) {
        int q = lowerUrl.indexOf('?');
        String p = q > 0 ? lowerUrl.substring(0, q) : lowerUrl;
        return p.endsWith(".vrm") || p.endsWith(".glb") || p.endsWith(".pmx")
                || p.endsWith(".vmd") || p.endsWith(".pack") || p.endsWith(".charpack");
    }

    private void populateCuratedCards() {
        cardsContainer.removeAllViews();
        addSectionHeader("精选高精度开源角色（免登录 · 实机预览 · 一键直装）");

        List<DirectItem> curated = new ArrayList<>();
        curated.add(new DirectItem(
                "知更鸟 Robin (绝区零 ZZZ 原生高精度)",
                "29,444 顶点 · 16套原生动作 · 14微表情 · 6材质图层 (~72MB)",
                "ZZZ PACK",
                "https://raw.githubusercontent.com/showtime2874821216-dev/12-11-2026-Robin-in-C/main/web/assets/",
                "", R.drawable.thumb_robin, "robin.pack", true));
        curated.add(new DirectItem(
                "爱丽丝 AliciaSolid (官方 VRM 0.x 少女)",
                "52,849 顶点 · 48条物理链 · 支持直接摆拍与 VMD 舞蹈 (7.6MB)",
                "VRM 0.x",
                "https://raw.githubusercontent.com/vrm-c/UniVRM/master/Tests/Models/Alicia_vrm-0.51/AliciaSolid_vrm-0.51.vrm",
                "", R.drawable.thumb_alicia, "AliciaSolid.vrm", false));
        curated.add(new DirectItem(
                "VRoid 官方少女示例 (VRM 1.0 高精度)",
                "24,951 顶点 · 79条头发/裙摆弹簧链 · 原生 MToon 渲染 (11MB)",
                "VRM 1.0",
                "https://raw.githubusercontent.com/pixiv/three-vrm/dev/packages/three-vrm/examples/models/VRM1_Constraint_Twist_Sample.vrm",
                "https://raw.githubusercontent.com/vrm-c/vrm-specification/master/samples/VRM1_Constraint_Twist_Sample/screenshot/screenshot.jpg",
                0, "VRoid_Sample_v1.vrm", false));
        curated.add(new DirectItem(
                "Seed-san (VRM 1.0 官方标准角色)",
                "VRM Consortium 官方开源二次元角色 · 完整骨骼与表情 (10MB)",
                "VRM 1.0",
                "https://raw.githubusercontent.com/vrm-c/vrm-specification/master/samples/Seed-san/vrm/Seed-san.vrm",
                "https://raw.githubusercontent.com/vrm-c/vrm-specification/master/samples/Seed-san/screenshot/screenshot.png",
                0, "Seed-san.vrm", false));

        for (DirectItem it : curated) addVisualCard(it);
    }

    /**
     * Live Direct-File Crawler: searches public GitHub repositories, inspects their git trees to locate
     * REAL direct raw .vrm / .glb / .pmx / .vmd download URLs + real repo preview images (never user avatars!).
     */
    private void runDirectFileCrawler() {
        final String query = searchInput.getText().toString().trim();
        if (query.isEmpty()) {
            populateCuratedCards();
            return;
        }
        cardsContainer.removeAllViews();
        addSectionHeader("正在公开仓库采集可直下的 3D 文件: \"" + query + "\" ...");

        exec.execute(() -> {
            List<DirectItem> found = new ArrayList<>();
            String err = null;
            try {
                String suffix = (filterExt == 1) ? " vrm OR glb" : (filterExt == 2 ? " vmd mmd" : " vrm OR vmd OR pmx");
                String api = "https://api.github.com/search/repositories?q="
                        + URLEncoder.encode(query + suffix, "UTF-8")
                        + "&sort=stars&per_page=8";
                JSONObject root = fetchJson(api);
                JSONArray repos = root.optJSONArray("items");
                if (repos != null) {
                    for (int i = 0; i < repos.length() && found.size() < 18; i++) {
                        JSONObject r = repos.getJSONObject(i);
                        String fullName = r.optString("full_name", "");
                        String branch = r.optString("default_branch", "main");
                        if (fullName.isEmpty()) continue;

                        try {
                            JSONObject treeObj = fetchJson("https://api.github.com/repos/" + fullName
                                    + "/git/trees/" + branch + "?recursive=1");
                            JSONArray tree = treeObj.optJSONArray("tree");
                            if (tree == null) continue;
                            /* Only accept actual preview/screenshot images from the repo — never GitHub user avatars */
                            String repoThumb = "";
                            for (int t = 0; t < tree.length(); t++) {
                                String p = tree.getJSONObject(t).optString("path", "");
                                String pl = p.toLowerCase(Locale.ROOT);
                                if (pl.endsWith(".png") || pl.endsWith(".jpg") || pl.endsWith(".jpeg") || pl.endsWith(".webp")) {
                                    if (pl.contains("preview") || pl.contains("thumb") || pl.contains("screenshot") || pl.contains("cover")) {
                                        repoThumb = rawGithubUrl(fullName, branch, p);
                                        break;
                                    }
                                }
                            }
                            int perRepo = 0;
                            for (int t = 0; t < tree.length() && perRepo < 4 && found.size() < 18; t++) {
                                JSONObject node = tree.getJSONObject(t);
                                if (!"blob".equals(node.optString("type", ""))) continue;
                                String p = node.optString("path", "");
                                String pl = p.toLowerCase(Locale.ROOT);
                                long sz = node.optLong("size", 0L);
                                if (sz < 2048 || sz > 95L * 1024L * 1024L) continue;

                                boolean match = false;
                                String badge = "";
                                if (filterExt != 2 && pl.endsWith(".vrm")) { match = true; badge = "VRM"; }
                                else if (filterExt != 2 && pl.endsWith(".glb")) { match = true; badge = "GLB"; }
                                else if (filterExt == 0 && pl.endsWith(".pmx")) { match = true; badge = "PMX"; }
                                else if (filterExt != 1 && pl.endsWith(".vmd")) { match = true; badge = "VMD舞蹈"; }
                                if (!match) continue;

                                int sl = p.lastIndexOf('/');
                                String fname = sl >= 0 ? p.substring(sl + 1) : p;
                                String rawUrl = rawGithubUrl(fullName, branch, p);
                                String mb = String.format(Locale.US, "%.1f MB", sz / 1048576.0);
                                found.add(new DirectItem(fname, fullName + " · " + mb + " · 免登录直链",
                                        badge, rawUrl, repoThumb, 0, fname, false));
                                perRepo++;
                            }
                        } catch (Throwable ignored) {}
                    }
                }
            } catch (Throwable t) {
                err = t.getMessage();
            }

            final String fErr = err;
            runOnUiThread(() -> {
                cardsContainer.removeAllViews();
                if (fErr != null) {
                    addSectionHeader("采集受限或网络错误: " + fErr + "（请稍后重试或切到内置嗅探浏览器）");
                    return;
                }
                if (found.isEmpty()) {
                    addSectionHeader("未在公开仓库找到匹配直链文件，建议换英文关键词（如 miku / anime / vroid / dance）");
                    return;
                }
                addSectionHeader("已采集到 " + found.size() + " 个可一键直装的真实 3D 文件");
                for (DirectItem it : found) addVisualCard(it);
            });
        });
    }

    private static String rawGithubUrl(String fullName, String branch, String path) {
        String[] segs = path.split("/");
        StringBuilder sb = new StringBuilder("https://raw.githubusercontent.com/")
                .append(fullName).append('/').append(branch);
        for (String s : segs) {
            try { sb.append('/').append(URLEncoder.encode(s, "UTF-8").replace("+", "%20")); }
            catch (Throwable e) { sb.append('/').append(s); }
        }
        return sb.toString();
    }

    private void addVisualCard(final DirectItem it) {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.HORIZONTAL);
        card.setGravity(Gravity.CENTER_VERTICAL);
        card.setPadding(dp(10), dp(10), dp(10), dp(10));
        card.setBackground(pillBg(0xFF131D33, 0x3366C2FF, dp(16)));

        /* Rounded Thumbnail Frame (shows real portrait, or clean format emblem if none) */
        FrameLayout thumbBox = new FrameLayout(this);
        thumbBox.setBackground(pillBg(0xFF1B2B4B, 0x447CB7FF, dp(12)));
        thumbBox.setClipToOutline(true);
        LinearLayout.LayoutParams imgLp = new LinearLayout.LayoutParams(dp(64), dp(64));
        imgLp.rightMargin = dp(10);

        TextView fallbackLbl = new TextView(this);
        fallbackLbl.setText(it.badge);
        fallbackLbl.setTextColor(0xFF9AC3FF);
        fallbackLbl.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        fallbackLbl.setGravity(Gravity.CENTER);
        thumbBox.addView(fallbackLbl, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        final ImageView thumb = new ImageView(this);
        thumb.setScaleType(ImageView.ScaleType.CENTER_CROP);
        thumbBox.addView(thumb, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        card.addView(thumbBox, imgLp);

        if (it.localThumbRes != 0) {
            thumb.setImageResource(it.localThumbRes);
            fallbackLbl.setVisibility(View.GONE);
        } else if (it.thumbUrl != null && !it.thumbUrl.isEmpty()) {
            exec.execute(() -> {
                Bitmap bmp = fetchThumb(it.thumbUrl);
                if (bmp != null) {
                    runOnUiThread(() -> {
                        thumb.setImageBitmap(bmp);
                        fallbackLbl.setVisibility(View.GONE);
                    });
                }
            });
        }

        /* Info column */
        LinearLayout info = new LinearLayout(this);
        info.setOrientation(LinearLayout.VERTICAL);

        LinearLayout titleRow = new LinearLayout(this);
        titleRow.setOrientation(LinearLayout.HORIZONTAL);
        titleRow.setGravity(Gravity.CENTER_VERTICAL);

        TextView badge = new TextView(this);
        badge.setText(it.badge);
        badge.setTextColor(0xFFFFFFFF);
        badge.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
        badge.setPadding(dp(6), dp(2), dp(6), dp(2));
        int bCol = it.badge.contains("VMD") ? 0xFF9333EA : (it.isRobinPack ? 0xFF0EA5E9 : 0xFF2563EB);
        badge.setBackground(pillBg(bCol, 0x33FFFFFF, dp(6)));
        addRightMargin(titleRow, badge, dp(6));

        TextView t = new TextView(this);
        t.setText(it.title);
        t.setTextColor(0xFFFFFFFF);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        t.setSingleLine(true);
        titleRow.addView(t, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        info.addView(titleRow);

        TextView sub = new TextView(this);
        sub.setText(it.sub);
        sub.setTextColor(0xFF9AB0D4);
        sub.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        sub.setPadding(0, dp(4), 0, 0);
        info.addView(sub);
        card.addView(info, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView dlBtn = makePill("一键直装", 0xFF0FA968, 0xFFFFFFFF);
        dlBtn.setOnClickListener(v -> {
            if (it.isRobinPack) startRobinDownload(it.downloadUrl);
            else startSmartDownload(it.downloadUrl, it.fileName, null, null);
        });
        LinearLayout.LayoutParams bLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        bLp.leftMargin = dp(8);
        card.addView(dlBtn, bLp);

        LinearLayout.LayoutParams cLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        cLp.bottomMargin = dp(8);
        cardsContainer.addView(card, cLp);
    }

    private static Bitmap fetchThumb(String urlStr) {
        try {
            HttpURLConnection c = (HttpURLConnection) new URL(urlStr).openConnection();
            c.setConnectTimeout(6000);
            c.setReadTimeout(8000);
            c.setRequestProperty("User-Agent", "AnyDoll3D/3.0");
            if (c.getResponseCode() != 200) { c.disconnect(); return null; }
            try (InputStream in = c.getInputStream()) {
                BitmapFactory.Options o = new BitmapFactory.Options();
                o.inSampleSize = 2;
                return BitmapFactory.decodeStream(in, null, o);
            } finally {
                c.disconnect();
            }
        } catch (Throwable t) {
            return null;
        }
    }

    private static JSONObject fetchJson(String urlStr) throws Exception {
        HttpURLConnection conn = (HttpURLConnection) new URL(urlStr).openConnection();
        conn.setConnectTimeout(12000);
        conn.setReadTimeout(15000);
        conn.setRequestProperty("User-Agent", "AnyDoll3D/3.0");
        conn.setRequestProperty("Accept", "application/json");
        int code = conn.getResponseCode();
        if (code != 200) { conn.disconnect(); throw new Exception("HTTP " + code); }
        StringBuilder sb = new StringBuilder();
        try (BufferedReader br = new BufferedReader(new InputStreamReader(conn.getInputStream(), StandardCharsets.UTF_8))) {
            String line;
            while ((line = br.readLine()) != null) sb.append(line);
        } finally {
            conn.disconnect();
        }
        return new JSONObject(sb.toString());
    }

    private void showDirectUrlDialog() {
        EditText et = new EditText(this);
        et.setHint("粘贴 .vrm / .glb / .pmx / .vmd / .zip 直链 URL");
        et.setInputType(InputType.TYPE_TEXT_VARIATION_URI);
        new AlertDialog.Builder(this)
                .setTitle("直链 URL 下载导入")
                .setView(et)
                .setPositiveButton("下载导入", (d, w) -> {
                    String u = et.getText().toString().trim();
                    if (!u.isEmpty()) startSmartDownload(u, null, null, null);
                })
                .setNegativeButton("取消", null)
                .show();
    }

    private void startRobinDownload(String baseUrl) {
        showBanner("正在准备下载知更鸟 Robin...");
        exec.execute(() -> {
            ModelLibraryManager.ImportResult res = ModelLibraryManager.downloadOnlineRobinPack(
                    this, baseUrl, msg -> runOnUiThread(() -> showBanner(msg)));
            finishDownloadResult(res);
        });
    }

    private void startSmartDownload(String url, String fileName, String cookie, String ua) {
        showBanner("正在下载并解析: " + (fileName != null ? fileName : url));
        exec.execute(() -> {
            ModelLibraryManager.ImportResult res = ModelLibraryManager.downloadSmartUrl(
                    this, url, fileName, cookie, ua, msg -> runOnUiThread(() -> showBanner(msg)));
            finishDownloadResult(res);
        });
    }

    private void finishDownloadResult(ModelLibraryManager.ImportResult res) {
        runOnUiThread(() -> {
            progressBanner.setVisibility(View.GONE);
            if (res.error != null || (res.entry == null && res.vmdEntry == null)) {
                Toast.makeText(this, res.error != null ? res.error : "导入失败", Toast.LENGTH_LONG).show();
            } else {
                String msg = res.entry != null ? ("已加载角色: " + res.entry.name) : ("已加载舞蹈: " + res.vmdEntry.name);
                Toast.makeText(this, msg, Toast.LENGTH_SHORT).show();
                Intent data = new Intent();
                data.putExtra(EXTRA_IMPORTED_TYPE, res.entry != null ? "model" : "vmd");
                setResult(RESULT_OK, data);
                finish();
            }
        });
    }

    private void showBanner(String msg) {
        progressBanner.setText(msg);
        progressBanner.setVisibility(View.VISIBLE);
    }

    private void addSectionHeader(String text) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(0xFF7CB7FF);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        tv.setPadding(dp(4), dp(8), dp(4), dp(6));
        cardsContainer.addView(tv);
    }

    private TextView makeTabButton(String text, boolean active) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setGravity(Gravity.CENTER);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        tv.setPadding(dp(8), dp(9), dp(8), dp(9));
        styleTabButton(tv, active);
        return tv;
    }

    private void styleTabButton(TextView tv, boolean active) {
        tv.setTextColor(active ? 0xFFFFFFFF : 0xFF9AB0D4);
        tv.setBackground(pillBg(active ? 0xFF1F6FEB : 0xFF131D33, active ? 0x55FFFFFF : 0x3366C2FF, dp(12)));
    }

    private TextView makePill(String text, int bg, int fg) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(fg);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
        tv.setPadding(dp(11), dp(7), dp(11), dp(7));
        tv.setBackground(pillBg(bg, 0x3366C2FF, dp(13)));
        return tv;
    }

    private void addRightMargin(LinearLayout row, View child, int rMargin) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.rightMargin = rMargin;
        row.addView(child, lp);
    }

    private GradientDrawable pillBg(int fill, int stroke, int radiusPx) {
        GradientDrawable gd = new GradientDrawable();
        gd.setColor(fill);
        gd.setCornerRadius(radiusPx);
        gd.setStroke(dp(1), stroke);
        return gd;
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }
}
