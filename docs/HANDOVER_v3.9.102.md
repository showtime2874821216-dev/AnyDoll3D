# AnyDoll3D 全项目技术交接文档（v3.9.102 → 下一轮接手）

- **交接时间**：2026-12-31 UTC
- **GitHub 仓库**：`https://github.com/showtime2874821216-dev/AnyDoll3D`
- **主开发分支**：`clean/robin-bare-body-rebuild`
- **最新代码基线**：`3896591`（`v3.9.102`，`versionCode 84`，APK 已发布，属于第一轮阶段版）
- **最新 Release**：`https://github.com/showtime2874821216-dev/AnyDoll3D/releases/tag/v3.9.102`
- **APK SHA256**：`e074d6d9343a4985392067918fa8dcfade2d226351980c6a17a95fe6b1f9265a`
- **Google Drive 验收报告目录 ID**：`1gZSRDx71Pb-FSotJhYEIQf8gGR4XupdN`

> **接手核心目标（尚未完全解决的用户诉求）**：
> 1. 液体模拟的**粘稠属性**（`1.0 → 8.0`）调高后必须呈现真正厚重、缓慢蠕动、动态拉丝的真实粘稠物理与视觉表现（v3.9.102 仅压低速度导致高粘稠趋近“冻死”，且 1.4/4.5/8.0 存在非单调问题）；
> 2. 彻底修复**全模态模型**（Robin / 内置 Demo / VRM / PMX）液体**不贴合**与**严重错误位移**（包括大动作姿势下的悬空水条、口部/面部偏移、膝盖侧面横向拉扁凸出等，根因已全部精准定位见 §2）；
> 3. 修复完成后执行**多角度全面近距离目视验收**（离屏渲染全模态 + 逐张识图验收），通过后发布 `v3.9.103`（`versionCode 85`）。

---

## 1. 项目全进度总览（v3.9.90 → v3.9.102）

| 版本 | Commit / versionCode | 核心交付内容 | 状态 |
|---|---|---|---|
| v3.9.90–v3.9.96 | 历史基线 | Robin 原生 2K 资产包、面部/凝视/30指单手/脚趾/镜像/Arm-IK 隔离、`.adanim v2`、全模态渲染管线 | ✅ 已完成 |
| v3.9.97 | `f1f7f15` | 全模态液体物理基础框架（Robin / Demo / VRM / PMX）、非 Android 主机 headless 步进支持 | ✅ 已完成 |
| v3.9.98 | `12794b3` | 360° 无限制自由相机、7 套镜头预设、3D 解析水珠（裙摆+面部/张嘴）、坐姿防穿模、Studio 磨砂 UI | ✅ 已完成 |
| v3.9.99 | `9937a97` | 全模态蕾丝扇形花边袜口、影棚灯光/Bloom/DOF、Fluid 2.0 悬丝/陀螺仪/骨骼分区重力、StudioUiKit 统一与壁纸同步 | ✅ 已完成 |
| v3.9.100 | `23ae838` | 连裤袜 Pantyhose 2.0（腰带罗纹/平缝）、8 种袜材（0..7，含棉袜/堆堆袜/丝绒/吊带袜）及材质感知湿润光学 | ✅ 已完成 |
| v3.9.101 | `bc0f20e` (vc 83) | 360° 贴合打结菱形渔网袜 & 渔网连裤袜、全模态自动 3D 腿部中心线（消除三平面重影与 25–30mm X/Z 偏移） | ✅ 已完成 |
| **v3.9.102** | `3896591` (vc 84) | 第一轮粘稠度与贴合度修复：增强高粘稠终端速度/屈服钉扎/阻力；口部悬丝贴下巴回收；通用模型口部跟随头骨；缩短雨滴悬空拖尾；新增 `[10/10]` 单测 | ⚠️ **阶段版（未完结）** |

---

## 2. 已精准定位的深层根因（下一轮直接按此修复）

### 2.1 液体不贴合与严重错误位移（5 处核心 Bug）

1. **`v_rest`（静态 T-Pose 空间）与 `world/posed`（蒙皮后空间）混用**
   - `engine/robin_core/draw_gl.c:1015`（丝袜 Shader）和 `engine/universal/uni_gl_shaders.h:665`（Universal 全身 Shader）片元着色器都是拿 **`v_rest`** 与 `fd_p0[i].xyz` / `fd_mouth.xyz` 做距离比较。
   - 但 `engine/bridge/anydoll_engine.c:756-760`（Robin）和 `777-789`（Universal）用当前帧蒙皮头骨矩阵（`fr.deform` / `bone_world`）将 `mouth_pos` 变换到了 **Posed 空间**！角色一旦呼吸、转头、低头或做动作，`fd_mouth` 就和 `v_rest` 严重错位，同时 `layer==2` 头部水珠也会被拉偏飘离脸部。
   - Robin 触摸泼溅 `engine/bridge/anydoll_engine.c:3340-3341` 中 `layer==0` 传 `rest`，而 `layer==1/2` 传 `arm_p`（Posed 骨架空间），需与 `engine/robin_core/shaders/*`（`eval_robin_drops_3d`，约 L89–90、L254–319）核对对齐，确保 **CPU 存储空间 = 代理投影空间 = UBO 空间 = Shader 采样空间**。

2. **3D 悬丝与空中液滴缓冲区 `out_8f` 空间错配（导致悬空水条）**
   - `stocking_lab_pack_strands`（`engine/robin_core/stocking_lab.h:1551-1637`）直接把 `d->pos`（REST 空间）写入空中粒子 quad 缓冲 `out_8f`，但 `engine/bridge/anydoll_engine.c:945-955`（Robin）与 `998-1000`（Universal）是在 **World/Posed 空间**渲染空中粒子的！
   - 角色摆动作时，裙摆/厚液滴生成的悬丝停留在 T-pose 空气中，与人体完全脱离。
   - **修复方案**：每个 `SlabDrop3D` 记录绑定骨骼索引（头/胸/左右大腿/左右小腿/裙摆），在 `pack_liquid_air_particles` 输出到 `out_8f` 前，用对应骨骼当前帧蒙皮矩阵把附着点从 rest 变换到 posed/world 空间再生成悬丝与滴落；口部悬丝两端用当前帧真实头骨矩阵变换后的上下唇坐标及头骨局部朝向生成。

3. **Universal Shader 法线空间混用**
   - `engine/universal/uni_gl_shaders.h:665` 调用 `sample_uni_wet_and_drops(v_rest, N, ...)`，传入了 **World/Posed 法线 `N`**，却在 `eval_uni_drops_3d`（L227）里与 Rest 空间液滴法线 `dn = fd_p1[i].xyz` 做 `dot(N, dn) < 0.08` 门控。转身或抬腿时水珠会突然消失或错投到背面。
   - **修复方案**：Universal 顶点着色器输出 rest 法线 `v_rn`（参考 Robin `draw_gl.c:482`），`eval_uni_drops_3d` 统一在 rest 空间用 `(v_rest, v_rn)` 计算，仅最终光照扰动转回世界切空间。

4. **粗糙解析代理（圆柱/圆锥/椭球）不贴合真实网格（已实拍到膝盖横凸缺陷）**
   - `engine/robin_core/stocking_lab.h:1342-1405` 中 `layer==1` 硬拉向 `r_cone = max(torso_r, 0.125) + (yh - y) * 0.54`，`layer==2` 硬拉向固定椭球 `(0.082, 0.098, 0.092)`，下巴滴落硬编码落到 `chest_p`，`layer==0` 拉向圆柱中心线，与 Robin 弯曲膝盖和任意 VRM/PMX 真实网格存在厘米级偏差。
   - v3.9.102 侧面近景渲染已暴露缺陷：**Robin 侧面膝盖前侧有一颗水珠像横着凸出一块（形状拉扁异常）**，根因是液滴位置偏离真实膝盖网格 + Shader 壳层容差过大（`shell_tol = max(rad*3.0, 0.024)` / `max(rad*3.4, 0.032)`）导致在掠射轮廓被斜向拉长。
   - **修复方案**：
     - 模型加载时从真实 rest 顶点采样按部位的极坐标半径查找表 `r_profile[region][N_Y][N_THETA]`（零运行时开销，自动贴合 Robin / Demo / 任意 VRM / 任意 PMX 的膝盖、胸、脸、裙摆外轮廓）；
     - 收紧 Shader 壳层容差 `shell_tol`（例如 `min(rad * 1.6, 0.012)`）并提高法线门控（`dot(RN, dn) > 0.35`）。

5. **Universal 触摸射线泼溅坐标核验**
   - 核查 `pick_universal_surface`（`engine/bridge/anydoll_engine.c:3250-3290`）与 `stocking_lab_splash_world`（`engine/robin_core/stocking_lab.h:915-937`），确保写入 `SlabDrop3D` 的位置和法线严格来自 rest 顶点与 rest 法线，不混入 world 值。

### 2.2 高粘稠度流变学与视觉光学未达标

- v3.9.102 实测 10 秒平均下滑：`visc 1.4 → 18.4mm`、`visc 4.5 → 25.1mm`（非单调）、`visc 8.0 → 0.3mm`（近乎冻死）。
- **目标流变学标定（`visc 1.0 → 8.0` 严格单调）**：
  - `1.0–1.4`（水）：低屈服、快滑落（~150–300 mm/s）、薄湿痕、无悬丝；
  - `2.8–4.0`（乳液）：中屈服、缓慢可见流动（~25–60 mm/s）、中等圆顶、短拉丝；
  - `6.5–8.0`（高粘稠/糖浆）：小液滴钉扎不掉，**大/汇聚液滴缓慢蠕动（~3–12 mm/s，不冻死）**、更厚圆顶（大 `radius` + 强法线隆起）、更长缓慢拉伸的粘性尾迹 `tail_len`、高阻尼慢融合、悬丝随时间缓慢拉长变细并在超过阈值长度后断裂滴落；
  - 通过 UBO 将归一化 `viscosity` 传入 Robin 与 Universal 片元着色器，高粘稠时增强凸起法线、接触边缘阴影 AO 与浑浊厚重光泽，使视觉上清晰可辨。

---

## 3. 本地环境搭建与认证配置

### 3.1 运行环境（Antigravity 云端 Ubuntu 24.04 VM）

预装工具链（无需额外安装）：
- `gcc 13.3.0`（含 ASan/UBSan）
- `Python 3.12.16` + `Pillow 13.0.0`（`PIL` 用于离屏 PPM → PNG 转换与拼图标注）
- `gh`（GitHub CLI，已连账号 `showtime2874821216-dev`）、`gdrive`（Google Drive CLI，已连账号 `showtime2874821216@gmail.com`）

若新会话 VM 尚未克隆仓库：
```bash
git clone -b clean/robin-bare-body-rebuild https://github.com/showtime2874821216-dev/AnyDoll3D.git /home/antigravity/AnyDoll3D
```

### 3.2 Git 认证与密钥安全说明

> **安全铁律**：本文档、Git 仓库、Drive 文档与聊天记录**不保存任何明文 GitHub PAT / 密钥**。

下一轮接手认证方式：
1. **首选（免密钥）**：直接使用 Antigravity 已连接的 `github` 插件——先运行 `gh auth status` 自动配置 git credential helper，即可 `git push`、`gh workflow run`、`gh release create`。
2. **备选（若需用户个人 PAT 触发 Workflow / 推送）**：
   - 通过安全凭据卡片（`<credential-card>`）向用户请求 PAT（不要让用户在聊天中明文粘贴）；
   - 仅写入本机 VM 的 `~/.anydoll_pat`（`chmod 600`）和 `~/.git-askpass.sh`（`chmod 700`）：
     ```sh
     #!/bin/sh
     case "$1" in
       *Username*) echo "showtime2874821216-dev" ;;
       *) cat "$HOME/.anydoll_pat" ;;
     esac
     ```
   - 推送命令（绕过系统 helper 防止 403）：
     ```bash
     GIT_TERMINAL_PROMPT=0 GIT_ASKPASS="$HOME/.git-askpass.sh" git -c credential.helper= push origin clean/robin-bare-body-rebuild
     ```

---

## 4. 编译、测试与离屏目视验收方法

### 4.1 与 CI 完全一致的 C11 ASan+UBSan 测试（必跑）

```bash
cd /home/antigravity/AnyDoll3D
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
  -lm -o /tmp/test_engine && /tmp/test_engine
```

- 同时建议额外附加 `-DANYDOLL_HEADLESS=1` 跑一遍 headless 变体。
- 检查改动文件 `CRLF = 0`：`git diff --name-only | xargs grep -lc $'\r'`（输出全为 0）。

### 4.2 离屏多角度近景渲染目视验收（CPU 软件光栅化管线）

无 GPU 环境下验证视觉效果的标准方法：
1. **场景导出器（C11）**：在临时 C 文件顶部写 `#define ANYDOLL_HEADLESS 1` 并 `#include "anydoll_engine.c"`，与上面相同的 `.c` 文件编译（`-O1`）。
   - 加载真实 Robin 包（`android/app/src/main/assets/robin_builtin/robin.pack` + `look.side`）、内置 Demo（`anydoll_load_demo`）、合成 VRM（`anydoll_load_glb`）和合成 PMX（`anydoll_load_pmx`）。
   - 分别施加待机姿势与大动作姿势（坐姿/抬腿/转头/张嘴），在不同粘稠度（`1.4 / 3.0 / 6.8 / 8.0`）下泼溅并步进多帧（如 0.5s、2s、6s）。
   - 导出二进制场景：蒙皮顶点 `pts`、静态顶点 `rest`、静态法线 `rn`、三角面 `tris`、`256×128×4` 湿润图、`776-float` `FluidDrops` UBO、以及 **`air_buf[96*8]`（3D 悬丝与空中液滴）**。
2. **CPU 光栅化器（C11 `-O2`）**：复刻 GLES3 丝袜/皮肤/湿润膜/3D 解析水珠与 3D 悬丝线段渲染，按正/侧/背/脸部特写/裙摆特写输出 PPM → 用 Python PIL 转 PNG 并添加标注 → **逐张用 `view_file` 目视验收**，确认无误后再提交推送。

### 4.3 发版流水线（CI → 校验 → Release → Drive 报告）

1. **绝不修改 `.github/workflows/build-android.yml`**；仅在 `android/app/build.gradle` 递增版本（下一版 `versionCode 85`、`versionName "3.9.103"`）。
2. 提交作者用 `AnyDoll3D Bot <bot@anydoll3d.local>`，推送至 `clean/robin-bare-body-rebuild`。
3. 触发 CI Workflow ID `468056492`：
   ```bash
   curl -s -X POST -H "Authorization: token $(cat ~/.anydoll_pat)" -H "User-Agent: a" \
     -H "Accept: application/vnd.github+json" \
     https://api.github.com/repos/showtime2874821216-dev/AnyDoll3D/actions/workflows/468056492/dispatches \
     -d '{"ref":"clean/robin-bare-body-rebuild"}'
   ```
4. 下载 Artifact `AnyDoll3D-arm64-v8a-APK`（包内文件名 `AnyDoll3D_v3.8.9_arm64_debug.apk`，发版重命名为 `AnyDoll3D_v3.9.103_arm64_debug.apk`），必须通过三项校验：
   - `APK Sig Block 42` 计数 ≥ 1；
   - `unzip -l $APK | grep -c "assets/xposed_init"` ≥ 1；
   - `readelf -sW libanydoll_core.so | grep -c "UND.*anydoll_"` == 0。
5. 发布 GitHub Release（`target_commitish: "clean/robin-bare-body-rebuild"`），上传校验通过的 APK。
6. 用 `gdrive mutate upload --parent 1gZSRDx71Pb-FSotJhYEIQf8gGR4XupdN --mime-type "application/vnd.google-apps.document" --json <report.html>` 上传图文验收报告到 Drive，并在 artifact 目录创建 2 个 `UserFacing: true` `.url.json` 书签。
7. 给用户提供手机一行安装命令（**铁律：绝不建议重启手机，否则会丢失临时 KernelSU root**）：
   ```bash
   curl -fL <release_apk_url> -o /data/local/tmp/anydoll_v39103.apk && echo "<sha256>  /data/local/tmp/anydoll_v39103.apk" | sha256sum -c - && pm install -r -d /data/local/tmp/anydoll_v39103.apk
   ```

---

## 5. 关键文件索引

| 文件 | 关键职责与位置 |
|---|---|
| `engine/robin_core/stocking_lab.h` | CPU 流体物理主引擎（粘稠度/膜厚 ~L305, L645；泼溅 ~L714, L915；步进/钉扎/阻力/代理投影 ~L975–1460；悬丝生成 ~L1551–1637） |
| `engine/bridge/anydoll_engine.c` | `sync_fluid_scene_state`（L738–810）、`pack_liquid_air_particles`（L436–455）、UBO/空气粒子提交（L939–1003）、触摸泼溅（L3250–3365） |
| `engine/robin_core/draw_gl.c` & `engine/robin_core/shaders/*` | Robin 丝袜 Shader（`FluidDrops` L570, L1004–1050）与身体/面部/裙摆 `eval_robin_drops_3d` |
| `engine/universal/uni_gl_shaders.h` | Universal（Demo/VRM/PMX）`eval_uni_drops_3d`（L211–285）及 L665（需将 `N` 改为 rest 法线 `v_rn`） |
| `engine/tests/test_engine.c` | C11 ASan+UBSan 10 项引擎测试（`[6/6]`–`[10/10]` 覆盖全模态流体、丝袜与粘稠度） |
| `android/app/src/main/java/com/anydoll/desk3d/ui/MainActivity.java` | 流体粘稠度滑块（1.0–8.0）及 4 档预设（~L1175–1201） |
| `android/app/build.gradle` | 当前 `versionCode 84` / `versionName "3.9.102"` |
