# AnyDoll3D 项目交接文档 — `v3.9.103` → 下一阶段（丝滑高刷 + 次世代液体 + 真实质感反馈）

> **交接对象**：Antigravity（反重力）会话无缝接手  
> **交接日期**：2027-01-02  
> **当前基线**：分支 `clean/robin-bare-body-rebuild`，版本 **`v3.9.103`**（`versionCode 85`），代码提交 `c802f6d`

---

## 1. 当前进度与已发布基线

- **GitHub 仓库 / 分支**：`showtime2874821216-dev/AnyDoll3D` / `clean/robin-bare-body-rebuild`
- **已发布版本**：`v3.9.103`（`versionCode 85`，CI Run `52927127797`）
  - Release 页面：`https://github.com/showtime2874821216-dev/AnyDoll3D/releases/tag/v3.9.103`
  - APK 直链：`https://github.com/showtime2874821216-dev/AnyDoll3D/releases/download/v3.9.103/AnyDoll3D_v3.9.103_arm64_debug.apk`（59.53 MB）
  - APK SHA256：`9e5625b0afa2c7f1956670b50412a19286c58ad402ab3b69299bcc6eff55b7fa`
  - 校验通过：`APK Sig Block 42 = 1`，`assets/xposed_init = 1`，`libanydoll_core.so` 未定义 `anydoll_` 符号 = `0`
- **Google Drive 项目目录**：`1gZSRDx71Pb-FSotJhYEIQf8gGR4XupdN`（已同步 `RELEASE_v3.9.103.md` 与本交接文档 `HANDOVER_v3.9.103.md`）

### `v3.9.103` 已彻底完成的工作
1. **全模态液体坐标空间统一（REST 空间）**：
   - `engine/robin_core/draw_gl.c` 新增静态 `vb_rest`（`loc=9` `a_rest`，`loc=10` `a_rest_nrm`）；`engine/universal/uni_gl.c` 新增 `vb_rnrm`（`loc=4` `a_rnrm`）。
   - `robin_gl_shaders.h`、`draw_gl.c`（`FS_STOCKING` / `FS_BARE_BODY` / `FS_FEET`）与 `uni_gl_shaders.h` 全部统一在 REST 空间（`v_rest`、`v_rn`）求值液滴与口部湿润。
   - `anydoll_engine.c` 触摸泼溅全图层严格分离 `rest/rest_nrm`（表面液滴）与 `world/world_nrm`（空中水花）。
2. **大动作 3D 悬丝实时跟随骨骼（POSED 空间）**：
   - `sync_fluid_scene_state` 实时提取 7 区骨骼 `rest→posed` 矩阵（`Hips/Skirt, Chest, Head, L/R Thigh, L/R Calf`）及 `mouth_posed + head_axes`。
   - `stocking_lab_pack_strands` 将口部与裙摆/身体悬丝全部变换至 POSED 空间，消除摆动作时悬丝滞留 T-pose 空气中的问题。
3. **真实网格轮廓查找表与贴合修正**：
   - `stocking_lab_build_profile()` 在加载时采样真实极坐标轮廓表 `r_profile`（`r_leg_r / r_leg_l / r_outer / r_head`）与实测裙摆下沿 `y_skirt_hem`（Robin ~0.62 m）。
   - 修正 Robin 唇面静态锚点至 `(0, 1.349, 0.0645)`（消除旧版 `z=0.092` 导致口部悬丝飘在鼻前 2.65 cm 的问题）；收紧着色器 `shell_tol = min(max(rad * 1.65, 0.006), 0.012)` 与 `dot(RN, dn) >= 0.35`，消除膝盖侧面凸出。
4. **单调粘稠度流变学（1.0 → 8.0）与光学联动**：
   - 2 s 滑落距离严格单调 `324.1 / 77.2 / 11.5 mm`（visc 1.4 / 4.5 / 8.0），高粘稠 8.0 持续缓慢蠕动 `69.1 mm / 10 s`（不再冻死）；`visc_n` 写入 UBO `fd_mouth.w` 驱动液珠凸度、接触线 AO、光学厚度与高光粗糙度。
   - C11 ASan+UBSan（标准 + Headless）10/10 全通过，离屏 CPU 光栅化多角度近景目视验收通过。

---

## 2. 用户最新反馈与核心瓶颈诊断（下一阶段主攻方向）

用户实机体验后的三大核心痛点：
1. **动画与操作流畅度远不如网页 3D 展示站（WebGL / Three.js / Sketchfab / VRoid 类网站）**，始终缺少那种“丝滑跟手、高帧率顺畅感”；
2. **液体/水滴特效仍停留在“贴图/圆点叠加”观感**，不够真实立体；
3. **模型整体真实质感与触控反馈**还不够有“实物/弹性/光影”冲击力。

以下为基于当前代码实测定位的 **逐行根因与重构方案**：

### 2.1 为什么 APP 动画始终不如网页 3D 流畅？（4 处实锤瓶颈）

1. **`Thread.sleep()` 硬锁 60 FPS 并与 Android VSync 冲突（头号卡顿/微抖动源）**
   - **位置**：`android/app/src/main/java/com/anydoll/desk3d/engine/DollGlRenderer.java` L305–L311：
     ```java
     int cap = (activeOptions != null && activeOptions.fpsCap >= 24) ? activeOptions.fpsCap : 60;
     long budgetNs = 1_000_000_000L / cap;
     long sleepNs = budgetNs - (System.nanoTime() - frameStart);
     if (sleepNs > 1_500_000L) Thread.sleep(...);
     ```
   - **根因**：在 `GLSurfaceView.onDrawFrame()` 里手写 `Thread.sleep` 会与 SurfaceFlinger / Choreographer VSync 错拍，经常错过 1 ms 导致整帧被拉长到 2 个 VSync 周期（33 ms 掉帧微卡顿）；且默认硬锁 60 FPS，完全浪费了 Honor WIN RT 等 120Hz/144Hz 屏幕。而网页 WebGL 的 `requestAnimationFrame` 原生锁死屏幕刷新率且无 `sleep` 抖动。
   - **解法**：移除 `onDrawFrame()` 内的 `Thread.sleep`；改为遵循屏幕原生刷新率（`Window.setFrameRate` / `Surface.setFrameRate` 支持 60/90/120Hz）+ `Choreographer` 对齐帧时间戳（平滑 `dt` 滤波，剔除偶发 GC 尖峰）。

2. **每帧单线程 CPU 蒙皮 + 多 MB 动态 VBO 反复上传（严重拖慢主渲染线程）**
   - **位置**：`engine/robin_core/draw_gl.c` L3427–L3488（`geom_scene_build_vb`、`bare_body_skin`、`bare_feet_skin`、`stock_subdiv_skin` 每次均 `glBufferData(NULL)` + `glBufferSubData`）与 `engine/universal/uni_gl.c`。
   - **根因**：每帧在 CPU 单核上重算全模型数万顶点蒙皮、法线与切线，再把数 MB 顶点流塞给 GPU；网页 Three.js / PlayCanvas 全部采用 **GPU 顶点着色器硬件蒙皮**（每帧仅上传 ~8–16 KB 骨骼矩阵 UBO，GPU 并行完成蒙皮耗时 < 0.1 ms）。
   - **解法**：
     - 优先将 Robin 与 Universal 蒙皮迁移至 **GLES 3.0 Vertex Shader 硬件蒙皮**（静态 VBO 存 `a_bones` + `a_weights`，每帧仅更新 `u_bone_mats[]` UBO；射线拾取按需才在 CPU 惰性求值，彻底释放每帧 CPU 算力）。
     - 过渡期若保留部分 CPU 形变（如裸体软体），至少移出冗余 `bare_feet_skin`/`stock_subdiv_skin` 重复计算，并用双缓冲 PBO/persistent mapping 或仅在可见时更新。

3. **片元着色器 64 液滴全屏循环 + 2K 超采 MSAA + 16-tap PCSS 阴影过重**
   - **位置**：`robin_gl_shaders.h`（`eval_robin_drops_3d` 64 次循环）、`draw_gl.c`（`FS_STOCKING` 64 次循环）、`uni_gl_shaders.h`（`eval_uni_drops_3d` 64 次循环）及 16-tap 阴影采样。
   - **根因**：移动端 Tile-based GPU（Adreno）对大分支循环和寄存器占用极敏感；每个像素跑 64 次液滴遍历叠加 2K MSAA + 16-tap 阴影，GPU 帧时间极易突破 8.3 ms（120Hz）甚至 16.6 ms（60Hz），一旦发热降频立刻卡顿。
   - **解法**：
     - 液滴数量未激活时严格早退（当前已按 `n_drops` break，但可进一步按 **8×8 / 16×16 屏幕或高度带 Bucket** 剔除，或将液滴渲染改为 **Screen-Space Fluid / Deferred Decal 实例化绘制**，只着色液滴覆盖的极小像素面积，GPU 开销直降 90%！）；
     - 阴影默认降为 4–8 tap + 旋转噪声（或半分辨率阴影），保持同等柔边但提速 2×。

4. **动画插值与镜头惯性缺少“电影感缓动”**
   - **位置**：`engine/robin_core/motion.c`（固定 `TICK_HZ = 60` 离散 tick）、`engine/universal/vmd_loader.c` L265（线性 `q_nlerp`，未还原 VMD 原生三次贝塞尔插值曲线）。
   - **解法**：
     - VMD 加载器解析并启用原生 **Bezier 曲线插值**（MMD 流畅感的核心之一）；
     - `motion.c` 高刷屏（90/120Hz）下用连续浮点时间直接做 SLERP/Hermite 采样，消除 60Hz tick 量化步进；
     - 相机旋转/缩放/平移加入 **critically-damped spring（临界阻尼弹簧）** 惯性，松手和微调时立刻拥有 Sketchfab 般的顺滑手感。

---

### 2.2 为什么液体/水滴效果仍不够真实？如何突破架构天花板？

当前 `v3.9.103` 已经把 **位置贴合、骨骼跟随、粘稠度物理速度** 修干净了，但受限于“64 个独立解析椭圆 + 2D 公告板点阵悬丝”的渲染范式，视觉上仍有 4 个硬伤：
1. **缺少 Metaball 融合（`smin`）**：相邻两颗水珠重叠时是硬切圆边界，没有真实液体融合时的“液桥拉伸/合并”观感 → **解法**：在液滴高度场求值中引入多项式平滑最小/最大融合（`smin` / `smax`），或改用低分辨率离屏 **Fluid Thickness & Normal FBO（Screen-Space Fluid Rendering）**，天然呈现水银/露珠/蜜液般的有机融合边缘！
2. **缺少屏幕空间真实折射（GrabPass）**：透明水珠目前只是调暗/提亮底色，没有真正弯曲放大底下的皮肤纹理与丝袜网眼 → **解法**：主不透明 Pass 后拷贝一次背景颜色纹理（`t_scene_color`，可降半分辨率），液滴 Pass 按 `nL.xy` 偏移 UV 采样 `t_scene_color` 并叠加轻微色散，透明水珠瞬间拥有“玻璃透镜”真实感！
3. **缺少 HDR 环境反射（Studio IBL / MatCap）**：单方向高光让水珠看起来像塑料白点，不像真实液体 → **解法**：内置一张 128×128 程序化 Studio 柔光箱 HDR 环境贴图（双侧条形柔光箱 + 顶部天光），液滴菲涅尔边缘反射该环境图，湿润皮肤与水珠立刻呈现摄影棚级真实反光！
4. **悬丝仍是 2D Billboard 串联**：拉近看像一串白色小点 → **解法**：将 `stocking_lab_pack_strands` 升级为 **连续 3D 管状 Ribbon / Catenary Tube Mesh**（沿悬链线生成 12 段渐变半径的 3D 圆柱/条带网格，两端粗、中间细、末端垂珠，共用折射 + IBL 着色器）。

---

### 2.3 如何提升模型真实质感与触控反馈？

1. **真实材质光照层次**：
   - 在保留卡通/二次元清透肤色的前提下，引入 **程序化 Studio IBL 环境反射**（按粗糙度区分：丝袜微丝绸各向异性高光、皮肤柔和润泽高光、金属饰品锐利环境反射、湿润区域粗糙度直降至 0.04）。
   - 皮肤阴影交界处增强 **Pre-integrated SSS（次表面散射暖红过渡）**，消除灰暗死阴影。
2. **触控与按压真实反馈**：
   - 轻触/捏住皮肤或大腿时，除了骨骼软体晃动，增加 **局部顶点微凹陷（Local Press Dent）+ 接触泛红/回弹波纹**；
   - 泼水/划过丝袜时，触发丝袜局部微震与水花重力惯性；
   - 结合 120Hz 高帧率，大幅提升发丝、裙摆、胸部/大腿软体物理的子步稳定性与跟手回弹质感。

---

## 3. 安全构建、测试与发版铁律（交接必守）

- **绝不修改 `.github/workflows/build-android.yml`**：新增 C11 代码必须放在现有 `.c` 或其包含的 stb 风格 `.h` 中。
- **C11 ASan+UBSan 测试命令**（必须跑通标准版与 `-DANYDOLL_HEADLESS=1` 变体，且改动文件 CRLF = 0）：
  ```bash
  gcc -std=c11 -O1 -g -Wall -Wextra -Wno-unused-function -Wno-misleading-indentation \
    -fsanitize=address,undefined \
    -Iengine/robin_core -Iengine/universal -Iengine/bridge \
    engine/robin_core/body.c engine/robin_core/geom.c engine/robin_core/live_app.c \
    engine/robin_core/motion.c engine/robin_core/motion_ik.c engine/robin_core/motion_layers.c \
    engine/robin_core/motion_spring.c engine/robin_core/pupil.c engine/robin_core/skirt_touch.c \
    engine/robin_core/draw_gl.c \
    engine/universal/uni_retarget.c engine/universal/uni_spring.c \
    engine/universal/glb_vrm_loader.c engine/universal/pmx_loader.c \
    engine/universal/vmd_loader.c engine/universal/uni_motion_lib.c \
    engine/universal/anydoll_demo.c engine/universal/uni_gl.c \
    engine/bridge/anydoll_engine.c engine/tests/test_engine.c \
    -lm -o ./build_test_engine && ./build_test_engine
  ```
- **发版流程**：
  1. 递增 `android/app/build.gradle` 的 `versionCode` / `versionName`；
  2. 提交并推送至 `clean/robin-bare-body-rebuild`；
  3. 触发 CI Workflow `468056492`（`workflow_dispatch`），等待 `completed/success`；
  4. 下载 `AnyDoll3D-arm64-v8a-APK`，重命名为 `AnyDoll3D_vX.Y.Z_arm64_debug.apk`，校验 `APK Sig Block 42 >= 1`、`assets/xposed_init >= 1`、`readelf -sW libanydoll_core.so` 中 `UND.*anydoll_ == 0` 并计算 SHA256；
  5. 发布 GitHub Release 并附带直链，自动同步发版记录至 Google Drive 目录 `1gZSRDx71Pb-FSotJhYEIQf8gGR4XupdN`（不上传 60MB APK）；
  6. 提供手机端一行 Root Shell `curl + sha256sum + pm install` 安装命令（**切勿建议重启手机**，Honor WIN RT 为临时 KernelSU Root）。
- **密钥安全**：本交接文档与仓库内**不含任何明文 GitHub PAT**；Antigravity 可直接使用已认证的 `gh` CLI 或本机安全凭据。
