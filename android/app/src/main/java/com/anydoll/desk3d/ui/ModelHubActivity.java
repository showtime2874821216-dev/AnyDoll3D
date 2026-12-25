package com.anydoll.desk3d.ui;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.graphics.Color;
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
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import com.anydoll.desk3d.model.ModelLibraryManager;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Multi-platform 3D Model & VMD Dance Online Search + Built-in WebView Model Sniffer.
 * - Tab 1: Direct API search (GitHub & Sketchfab downloadable models) + Curated 1-tap high-poly downloads + Direct URL.
 * - Tab 2: Full WebView browser with quick bookmarks for BOOTH (incl. R-18/NSFW), 模之屋 Aplaybox, VRoid Hub,
 *          BowlRoll (MMD/VMD), Sketchfab & GitHub — automatically intercepts .vrm/.glb/.pmx/.vmd/.pack/.zip downloads!
 */
public final class ModelHubActivity extends Activity {
    public static final String EXTRA_IMPORTED_TYPE = "imported_type"; /* "model" or "vmd" */

    private final ExecutorService exec = Executors.newFixedThreadPool(2);

    private TextView tabSearchBtn, tabBrowserBtn, progressBanner;
    private LinearLayout searchPane, browserPane, resultsList;
    private EditText searchInput, urlInput;
    private WebView webView;
    private ProgressBar webProgress;
    private int searchEngine = 0; /* 0=GitHub, 1=Sketchfab */

    private static final String[][] BOOKMARKS = {
        { "BOOTH (VRM)",     "https://booth.pm/zh-cn/browse/3D%20Models?tags%5B%5D=VRM" },
        { "BOOTH R-18",      "https://booth.pm/zh-cn/browse/3D%20Models?adult=include&tags%5B%5D=VRM" },
        { "模之屋 Aplaybox",  "https://www.aplaybox.com/model/model" },
        { "VRoid Hub",       "https://hub.vroid.com/en/models?is_downloadable=1" },
        { "BowlRoll (MMD)",  "https://bowlroll.net/file/index" },
        { "Sketchfab",       "https://sketchfab.com/3d-models?features=downloadable&sort_by=-likeCount" },
        { "GitHub VRM/VMD",  "https://github.com/search?q=vrm+avatar+OR+vmd+dance&type=repositories" }
    };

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
        title.setText("全网 3D 模型 & 舞蹈中心");
        title.setTextColor(0xFFFFFFFF);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        title.setPadding(dp(12), 0, 0, 0);
        header.addView(title, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView urlDlBtn = makePill("直链下载", 0xFF7B3FE4, 0xFFFFFFFF);
        urlDlBtn.setOnClickListener(v -> showDirectUrlDialog());
        header.addView(urlDlBtn);
        root.addView(header);

        /* Progress banner (hidden when idle) */
        progressBanner = new TextView(this);
        progressBanner.setTextColor(0xFFFFFFFF);
        progressBanner.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        progressBanner.setBackgroundColor(0xFF1A4B8C);
        progressBanner.setPadding(dp(14), dp(8), dp(14), dp(8));
        progressBanner.setVisibility(View.GONE);
        root.addView(progressBanner);

        /* Tab switcher */
        LinearLayout tabs = new LinearLayout(this);
        tabs.setOrientation(LinearLayout.HORIZONTAL);
        tabs.setPadding(dp(12), dp(8), dp(12), dp(8));
        tabSearchBtn = makeTabButton("聚合直搜 & 精选直下", true);
        tabBrowserBtn = makeTabButton("全网浏览器嗅探 (含BOOTH/模之屋/R18)", false);
        tabSearchBtn.setOnClickListener(v -> switchTab(0));
        tabBrowserBtn.setOnClickListener(v -> switchTab(1));
        LinearLayout.LayoutParams tLp1 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        tLp1.rightMargin = dp(6);
        tabs.addView(tabSearchBtn, tLp1);
        tabs.addView(tabBrowserBtn, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        root.addView(tabs);

        FrameLayout contentHost = new FrameLayout(this);
        searchPane = buildSearchPane();
        browserPane = buildBrowserPane();
        browserPane.setVisibility(View.GONE);
        contentHost.addView(searchPane, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        contentHost.addView(browserPane, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        root.addView(contentHost, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        setContentView(root);
        populateCuratedSection();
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
        searchPane.setVisibility(idx == 0 ? View.VISIBLE : View.GONE);
        browserPane.setVisibility(idx == 1 ? View.VISIBLE : View.GONE);
        styleTabButton(tabSearchBtn, idx == 0);
        styleTabButton(tabBrowserBtn, idx == 1);
        if (idx == 1 && webView != null && webView.getUrl() == null) {
            webView.loadUrl(BOOKMARKS[0][1]);
            urlInput.setText(BOOKMARKS[0][1]);
        }
    }

    private LinearLayout buildSearchPane() {
        LinearLayout pane = new LinearLayout(this);
        pane.setOrientation(LinearLayout.VERTICAL);
        pane.setPadding(dp(12), dp(4), dp(12), dp(12));

        /* Search bar */
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);

        searchInput = new EditText(this);
        searchInput.setHint("搜索角色/模型/VMD舞蹈 (如 Miku, Genshin, VRM, Dance)");
        searchInput.setHintTextColor(0xFF7D93B8);
        searchInput.setTextColor(0xFFFFFFFF);
        searchInput.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        searchInput.setSingleLine(true);
        searchInput.setImeOptions(EditorInfo.IME_ACTION_SEARCH);
        searchInput.setPadding(dp(12), dp(10), dp(12), dp(10));
        searchInput.setBackground(pillBg(0xFF131D33, 0xFF2B416E, dp(12)));
        searchInput.setOnEditorActionListener((v, actionId, ev) -> {
            if (actionId == EditorInfo.IME_ACTION_SEARCH || (ev != null && ev.getKeyCode() == KeyEvent.KEYCODE_ENTER)) {
                runApiSearch();
                return true;
            }
            return false;
        });
        row.addView(searchInput, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView goBtn = makePill("搜索", 0xFF1F6FEB, 0xFFFFFFFF);
        goBtn.setOnClickListener(v -> runApiSearch());
        LinearLayout.LayoutParams gLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        gLp.leftMargin = dp(8);
        row.addView(goBtn, gLp);
        pane.addView(row);

        /* Source chips */
        LinearLayout srcRow = new LinearLayout(this);
        srcRow.setOrientation(LinearLayout.HORIZONTAL);
        srcRow.setPadding(0, dp(8), 0, dp(8));
        final TextView ghChip = makePill("GitHub 模型/VMD直搜", 0xFF1F6FEB, 0xFFFFFFFF);
        final TextView sfChip = makePill("Sketchfab 可下载3D库", 0xFF1C2942, 0xFFC5D6F2);
        final TextView bChip  = makePill("去BOOTH/模之屋搜→", 0xFF5A2D9C, 0xFFFFFFFF);
        ghChip.setOnClickListener(v -> {
            searchEngine = 0;
            ghChip.setBackground(pillBg(0xFF1F6FEB, 0x55FFFFFF, dp(14)));
            sfChip.setBackground(pillBg(0xFF1C2942, 0x3366C2FF, dp(14)));
            if (searchInput.getText().length() > 0) runApiSearch();
        });
        sfChip.setOnClickListener(v -> {
            searchEngine = 1;
            sfChip.setBackground(pillBg(0xFF1F6FEB, 0x55FFFFFF, dp(14)));
            ghChip.setBackground(pillBg(0xFF1C2942, 0x3366C2FF, dp(14)));
            if (searchInput.getText().length() > 0) runApiSearch();
        });
        bChip.setOnClickListener(v -> {
            String q = searchInput.getText().toString().trim();
            switchTab(1);
            if (!q.isEmpty()) {
                try {
                    String u = "https://booth.pm/zh-cn/search/" + URLEncoder.encode(q + " VRM", "UTF-8") + "?adult=include";
                    webView.loadUrl(u);
                    urlInput.setText(u);
                } catch (Throwable ignored) {}
            }
        });
        addWithRightMargin(srcRow, ghChip, dp(6));
        addWithRightMargin(srcRow, sfChip, dp(6));
        srcRow.addView(bChip);
        pane.addView(srcRow);

        ScrollView scroll = new ScrollView(this);
        resultsList = new LinearLayout(this);
        resultsList.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(resultsList);
        pane.addView(scroll, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));
        return pane;
    }

    @SuppressLint("SetJavaScriptEnabled")
    private LinearLayout buildBrowserPane() {
        LinearLayout pane = new LinearLayout(this);
        pane.setOrientation(LinearLayout.VERTICAL);

        /* Quick Platform Bookmarks */
        HorizontalScrollView bmScroll = new HorizontalScrollView(this);
        bmScroll.setHorizontalScrollBarEnabled(false);
        LinearLayout bmRow = new LinearLayout(this);
        bmRow.setOrientation(LinearLayout.HORIZONTAL);
        bmRow.setPadding(dp(10), dp(4), dp(10), dp(6));
        for (final String[] bm : BOOKMARKS) {
            boolean isR18 = bm[0].contains("R-18");
            TextView chip = makePill(bm[0], isR18 ? 0xFF8C2155 : 0xFF1B2B4A, 0xFFFFFFFF);
            chip.setOnClickListener(v -> {
                webView.loadUrl(bm[1]);
                urlInput.setText(bm[1]);
            });
            addWithRightMargin(bmRow, chip, dp(6));
        }
        bmScroll.addView(bmRow);
        pane.addView(bmScroll);

        /* URL bar */
        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.HORIZONTAL);
        bar.setGravity(Gravity.CENTER_VERTICAL);
        bar.setPadding(dp(10), 0, dp(10), dp(6));

        TextView wbBack = makePill("◀", 0xFF1C2942, 0xFFEAF2FF);
        wbBack.setOnClickListener(v -> { if (webView.canGoBack()) webView.goBack(); });
        addWithRightMargin(bar, wbBack, dp(6));

        urlInput = new EditText(this);
        urlInput.setHint("输入任意模型网站地址...");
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

        TextView tip = new TextView(this);
        tip.setText("提示：支持在网站内登录账号/开启R-18，点击任意 .vrm/.glb/.pmx/.vmd/.zip 下载链接会自动拦截并导入 AnyDoll3D");
        tip.setTextColor(0xFF9AC3FF);
        tip.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        tip.setPadding(dp(12), dp(2), dp(12), dp(4));
        pane.addView(tip);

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
            @Override
            public void onProgressChanged(WebView view, int newProgress) {
                webProgress.setProgress(newProgress);
                webProgress.setVisibility(newProgress >= 100 ? View.GONE : View.VISIBLE);
            }
        });

        webView.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                String u = request.getUrl().toString();
                String low = u.toLowerCase();
                if (looksLikeDirectModelUrl(low)) {
                    String cookie = CookieManager.getInstance().getCookie(u);
                    String ua = view.getSettings().getUserAgentString();
                    String guess = URLUtil.guessFileName(u, null, null);
                    startSmartDownload(u, guess, cookie, ua);
                    return true;
                }
                urlInput.setText(u);
                return false;
            }

            @Override
            public void onPageFinished(WebView view, String url) {
                urlInput.setText(url);
            }
        });

        webView.setDownloadListener((url, userAgent, contentDisposition, mimetype, contentLength) -> {
            String cookie = CookieManager.getInstance().getCookie(url);
            String guess = URLUtil.guessFileName(url, contentDisposition, mimetype);
            startSmartDownload(url, guess, cookie, userAgent);
        });

        pane.addView(webView, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));
        return pane;
    }

    private static boolean looksLikeDirectModelUrl(String lowerUrl) {
        int q = lowerUrl.indexOf('?');
        String p = q > 0 ? lowerUrl.substring(0, q) : lowerUrl;
        return p.endsWith(".vrm") || p.endsWith(".glb") || p.endsWith(".pmx")
                || p.endsWith(".vmd") || p.endsWith(".pack") || p.endsWith(".charpack");
    }

    private void populateCuratedSection() {
        resultsList.removeAllViews();
        addSectionTitle("精选高精度一键直下（免翻墙直连）");

        addResultCard(
                "知更鸟 Robin (绝区零 ZZZ 原生高精度)",
                "原生 4贴图 PBR-Toon · 29,444 顶点 · 60套动作 · 2K超清实时阴影 (~72MB)",
                "一键下载",
                () -> startRobinDownload("https://raw.githubusercontent.com/showtime2874821216-dev/12-11-2026-Robin-in-C/main/web/assets/")
        );
        addResultCard(
                "爱丽丝 AliciaSolid (官方 VRM 0.x 二次元少女)",
                "52,849 顶点 · 完整人形骨骼 · 48条头发裙摆物理链 · 支持全部自定义姿态与VMD舞蹈 (7.6MB)",
                "一键下载",
                () -> startSmartDownload(
                        "https://raw.githubusercontent.com/vrm-c/UniVRM/master/Tests/Models/Alicia_vrm-0.51/AliciaSolid_vrm-0.51.vrm",
                        "AliciaSolid.vrm", null, null)
        );
        addResultCard(
                "VRoid 少女示例 (官方 VRM 1.0 高精度)",
                "24,951 顶点 · 79条弹簧物理链 · 原生 MToon 卡通渲染 · 支持自定义姿态与VMD舞蹈 (11MB)",
                "一键下载",
                () -> startSmartDownload(
                        "https://raw.githubusercontent.com/pixiv/three-vrm/dev/packages/three-vrm/examples/models/VRM1_Constraint_Twist_Sample.vrm",
                        "VRoid_Sample_v1.vrm", null, null)
        );

        addSectionTitle("各大模型/舞蹈平台快速入口（支持 SFW & NSFW / R-18）");
        addResultCard(
                "BOOTH 3D 模型库 (支持站内自由切换 R-18 / NSFW)",
                "海量二次元 VRM / MMD / FBX 角色与服装，内置浏览器登录即可一键拦截下载导入",
                "打开浏览",
                () -> { switchTab(1); webView.loadUrl(BOOKMARKS[1][1]); urlInput.setText(BOOKMARKS[1][1]); }
        );
        addResultCard(
                "模之屋 Aplaybox (国内最大 MMD 模型与 VMD 舞蹈库)",
                "原神 / 崩铁 / 绝区零 / 鸣潮 / 二次元原创 PMX 模型与海量 VMD 舞蹈动作",
                "打开浏览",
                () -> { switchTab(1); webView.loadUrl(BOOKMARKS[2][1]); urlInput.setText(BOOKMARKS[2][1]); }
        );
        addResultCard(
                "VRoid Hub & BowlRoll (免费 VRM 角色 / MMD VMD 动作)",
                "大量开源可下载的 VRM 虚拟形象与 MMD 经典舞蹈 .vmd 文件",
                "打开浏览",
                () -> { switchTab(1); webView.loadUrl(BOOKMARKS[3][1]); urlInput.setText(BOOKMARKS[3][1]); }
        );
    }

    private void runApiSearch() {
        final String query = searchInput.getText().toString().trim();
        if (query.isEmpty()) {
            populateCuratedSection();
            return;
        }
        resultsList.removeAllViews();
        addSectionTitle("正在搜索 " + (searchEngine == 0 ? "GitHub" : "Sketchfab") + ": " + query + " ...");

        exec.execute(() -> {
            List<String[]> hits = new ArrayList<>();
            String err = null;
            try {
                if (searchEngine == 0) {
                    String api = "https://api.github.com/search/repositories?q="
                            + URLEncoder.encode(query + " vrm OR pmx OR vmd OR mmd", "UTF-8")
                            + "&sort=stars&per_page=15";
                    JSONObject root = fetchJson(api);
                    JSONArray items = root.optJSONArray("items");
                    if (items != null) {
                        for (int i = 0; i < items.length(); i++) {
                            JSONObject it = items.getJSONObject(i);
                            String name = it.optString("full_name", "");
                            String desc = it.optString("description", "GitHub 3D 模型/动作仓库");
                            int stars = it.optInt("stargazers_count", 0);
                            String url = it.optString("html_url", "");
                            hits.add(new String[]{ name, "★" + stars + " · " + desc, url });
                        }
                    }
                } else {
                    String api = "https://api.sketchfab.com/v3/search?type=models&downloadable=true&count=15&q="
                            + URLEncoder.encode(query, "UTF-8");
                    JSONObject root = fetchJson(api);
                    JSONArray items = root.optJSONArray("results");
                    if (items != null) {
                        for (int i = 0; i < items.length(); i++) {
                            JSONObject it = items.getJSONObject(i);
                            String name = it.optString("name", "3D Model");
                            JSONObject user = it.optJSONObject("user");
                            String author = user != null ? user.optString("displayName", "") : "";
                            int vcnt = it.optInt("vertexCount", 0);
                            String url = it.optString("viewerUrl", "");
                            hits.add(new String[]{ name, "作者: " + author + " · " + vcnt + " 顶点 · 可下载 GLB", url });
                        }
                    }
                }
            } catch (Throwable t) {
                err = t.getMessage();
            }

            final String fErr = err;
            runOnUiThread(() -> {
                resultsList.removeAllViews();
                if (fErr != null) {
                    addSectionTitle("搜索出错: " + fErr + "（可点击上方「全网浏览器嗅探」直接访问各平台）");
                    return;
                }
                addSectionTitle("找到 " + hits.size() + " 个结果（点击在内置嗅探浏览器打开下载）");
                for (final String[] h : hits) {
                    addResultCard(h[0], h[1], "打开嗅探", () -> {
                        switchTab(1);
                        webView.loadUrl(h[2]);
                        urlInput.setText(h[2]);
                    });
                }
            });
        });
    }

    private static JSONObject fetchJson(String urlStr) throws Exception {
        HttpURLConnection conn = (HttpURLConnection) new URL(urlStr).openConnection();
        conn.setConnectTimeout(12000);
        conn.setReadTimeout(15000);
        conn.setRequestProperty("User-Agent", "AnyDoll3D/2.0");
        conn.setRequestProperty("Accept", "application/json");
        int code = conn.getResponseCode();
        if (code != 200) {
            conn.disconnect();
            throw new Exception("HTTP " + code);
        }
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
        showBanner("嗅探到下载任务: " + (fileName != null ? fileName : url));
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
                new AlertDialog.Builder(this)
                        .setTitle("下载导入提示")
                        .setMessage(res.error != null ? res.error : "导入失败")
                        .setPositiveButton("确定", null)
                        .show();
            } else {
                String msg = res.entry != null
                        ? ("已导入模型: " + res.entry.name)
                        : ("已导入舞蹈动作: " + res.vmdEntry.name);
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

    private void addSectionTitle(String text) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(0xFF7CB7FF);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        tv.setPadding(dp(4), dp(10), dp(4), dp(6));
        resultsList.addView(tv);
    }

    private void addResultCard(String title, String sub, String btnText, Runnable onClick) {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.HORIZONTAL);
        card.setGravity(Gravity.CENTER_VERTICAL);
        card.setPadding(dp(12), dp(11), dp(12), dp(11));
        card.setBackground(pillBg(0xFF131D33, 0x3366C2FF, dp(14)));

        LinearLayout texts = new LinearLayout(this);
        texts.setOrientation(LinearLayout.VERTICAL);
        TextView t = new TextView(this);
        t.setText(title);
        t.setTextColor(0xFFFFFFFF);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        TextView s = new TextView(this);
        s.setText(sub);
        s.setTextColor(0xFF9AB0D4);
        s.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        s.setPadding(0, dp(3), 0, 0);
        texts.addView(t);
        texts.addView(s);
        card.addView(texts, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView btn = makePill(btnText, 0xFF1F6FEB, 0xFFFFFFFF);
        btn.setOnClickListener(v -> onClick.run());
        LinearLayout.LayoutParams bLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        bLp.leftMargin = dp(8);
        card.addView(btn, bLp);

        LinearLayout.LayoutParams cLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        cLp.bottomMargin = dp(8);
        resultsList.addView(card, cLp);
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
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        tv.setPadding(dp(11), dp(7), dp(11), dp(7));
        tv.setBackground(pillBg(bg, 0x3366C2FF, dp(14)));
        return tv;
    }

    private void addWithRightMargin(LinearLayout row, View child, int rMargin) {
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
