# AnyDoll3D v4.0.0

Modular avatar architecture: verified accessory toggles, Category B bare-foot replacement, and PBR-Toon stockings. See `docs/AI_MODULAR_SOP.md`.

**纯 C11 + OpenGL ES 3.0 零引擎通用二次元 3D 角色桌面与动态壁纸引擎**

基于 [Robin-in-C](https://github.com/maracchi-konoenmuda/12-11-2026-Robin-in-C)（Apache-2.0）底层架构全面重构升级：在完整保留原版 ZZZ 4 贴图 PBR-Toon + 60Hz 状态机 + 双足 IK + 防穿模管线的同时，内置全新 **纯 C11 通用二次元角色引擎**，实现手机端**零电脑预处理、直接导入即跑**网上常见的二次元 3D 模型。

## 核心能力

### 1. 双引擎架构（单文件 280KB `libanydoll_core.so`）
- **引擎 A — ZZZ / Robin 原生高精度管线 (`engine/robin_core/`)**
  - 完整保留 `ROBINPK` 骨骼蒙皮、44 通道面部 Morph、60Hz 动作混合、双骨骼足部 IK、裙摆防穿模、4 贴图 PBR-Toon + SDF 脸部阴影 + 32-bit HDR 管线。
  - 已解耦 6 处 Robin 硬编码名称、扩容材质/贴图上限（64 材质 / 128 贴图）、新增缺失 `look.side` 时 CPU 自动切线合成、支持深色/浅色/透明壁纸背景。
- **引擎 B — 通用二次元模型直载引擎 (`engine/universal/`)**
  - **`.vrm` (VRM 0.x & 1.0)**：内置纯 C11 GLB/JSON 解析器，自动读取 `humanoid` 骨骼、MToon 卡通材质、`blendShapeMaster`/`expressions` 表情及 `secondaryAnimation`/`VRMC_springBone` 物理链。
  - **`.glb` (glTF 2.0)**：支持任意蒙皮模型及刚体附件，自动识别 `Bip001` / `Mixamo` / `Unity` / `VRM` 骨骼。
  - **`.pmx` / `.zip` (MMD 2.0 / 2.1)**：内置纯 C11 PMX 二进制解析器（支持 UTF-16LE 与 UTF-8、BDEF1/2/4/SDEF/QDEF 权重、乱序父骨骼拓扑排序、顶点表情 Morph、刚体物理链 + 多字符集 UTF-8/Shift-JIS/GBK ZIP 自动解压 + 贴图递归匹配与 TGA 解码）。
  - **世界空间四元数共轭重定向**：无论原模型局部骨骼轴如何定义、初始为 T-Pose 还是 A-Pose，均自动归一化至 `+Y` 朝上、`+Z` 朝前、1.65m 标准身高并自适应放臂，驱动呼吸、重心摇摆、7 种情绪、5 种互动动作、自动眨眼与陀螺仪/触控视线追踪。
  - **内置零版权测试角色（Aether-Chan）**：安装后无需任何外部素材即可立刻进入 3D 交互预览与动态壁纸。

### 2. 独立 Android App (`com.anydoll.desk3d`)
- **交互式 3D 预览工作室 (`MainActivity`)**：单指旋转、双指缩放与平移、单击角色触发挥手/微笑/惊讶互动、双击复位镜头、一键隐藏 UI 欣赏。
- **低功耗动态壁纸服务 (`DollWallpaperService`)**：独立 EGL14 OpenGL ES 3.0 渲染线程、4x MSAA 自适应降级、锁屏/后台立即暂停渲染与传感器、支持 30/60/120 FPS 帧率上限、桌面滑动视差与双击角色互动。

## 快速使用

1. 安装 `AnyDoll3D_v1.0.0_arm64_debug.apk`。
2. 点击底部 **「导入模型」**，直接选择手机里的 `.vrm`、`.glb`、`.pmx`、`.pack` 或包含模型与贴图的 `.zip` 压缩包（例如模之屋下载的 MMD 压缩包，或打包好的 `robin.pack` + `look.side` + 贴图 `.zip`）。
3. 点击 **「设为壁纸」** 即可将当前 3D 角色应用为桌面动态壁纸。
4. 若手里是 `.fbx` / `.obj` / `.blend` 模型，可用本仓库附带脚本一键转成 `.glb` 后拖入手机：
   ```bash
   blender --background --python tools/fbx_to_glb.py -- model.fbx model.glb
   ```

## 本地构建与测试

```bash
# 运行 C11 ASan + UBSan 引擎测试（内置角色 / VRM / PMX / Robin Pack）
gcc -std=c11 -O1 -g -Wall -Wextra -Wno-unused-function -Wno-misleading-indentation \
  -fsanitize=address,undefined \
  -Iengine/robin_core -Iengine/universal -Iengine/bridge \
  engine/robin_core/*.c engine/universal/*.c engine/bridge/anydoll_engine.c \
  engine/tests/test_engine.c -lm -o test_engine && ./test_engine

# 编译签名 Android arm64-v8a APK
chmod +x tools/build_apk_local.sh
./tools/build_apk_local.sh dist
```

## 开源与素材声明
- 引擎源码基于 Apache-2.0 协议；`engine/robin_core/` 源自 [Robin-in-C](https://github.com/maracchi-konoenmuda/12-11-2026-Robin-in-C) 并保留原始 `LICENSE` 与 `NOTICE`。
- 本仓库**不包含**任何第三方游戏版权模型素材，用户导入的第三方 VRM/MMD/游戏模型请遵守对应原作者与版权方许可协议。
