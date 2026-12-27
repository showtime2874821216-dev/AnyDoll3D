# Local PC render pipeline (phone-equivalent)

This directory builds the **same C11 engine + `draw_gl` shaders** used by the Android app as a local desktop
renderer. On Windows it runs through ANGLE D3D11 (OpenGL ES 3.0), so every texture/shader/option can be
tested on the PC before packaging.

## Current calibration (verified against the phone screenshots)

- `state.c` mirrors the phone's active state: `ROBIN_GPU_MEDIUM` (quality 0), render_scale 1.0, sharpen 0.72,
  background theme 0 (dark navy), floor on, outline on, auto_blink=true, look_at=true, 1272×2800 aspect.
  It advances the normal state machine (not a raw clip) so pupils/blush/eyes/hair look like the app.
- **Texture V orientation: ALL 17 atlases are uploaded GL-flipped** (standard WebGL/Android `flipY`).
  `make_rtex.py` flips every WebP row order before writing RTEX. This was the root cause of the earlier
  “wrong original”：只有 Face_D 翻转时眼睛对了，但衣服/头发/纹理细节仍错位；全部翻转后原版与手机截图一致。
  The bare body uses the same convention: `robin_bare_body.h` writes UV V **without** the old `1-v` extra flip.
  Do not flip just one atlas.
- `views.c` = phone-equivalent front/side/top/back, original vs nude, 1272×2800.
- `state.c` = state-machine idle + gesture-0 timeline captures.
- `details.c` = 2400×2400 detail shots (breast/neck/hand/elbow/feet/lower/knee/shoulder) at HIGH tier;
  use for close seam inspection, not a 1:1 phone-tier match.

## Local assets (not in the public repo)

Create a private folder (e.g. `C:\...\_work\robin_assets`) containing:

```
robin.pack
look.side
textures/*.webp      # the 17 original textures
```

Then run `python make_rtex.py <assets_dir>` once (it creates `textures/*.rtex`; needs Pillow).

## Build

```powershell
powershell -ExecutionPolicy Bypass -File tools\pc_render\build.ps1 -AngleDir C:\path\to\angle
# or set $env:ROBIN_ANGLE_DIR
```

Requires `gcc` (w64devkit) and three DLLs in `-AngleDir`: `libEGL.dll`, `libGLESv2.dll`, `d3dcompiler_47.dll`
(on this machine: `C:\Program Files\Epic Games\Launcher\Engine\Binaries\ThirdParty\CEF3\Win64`).

## Run

```powershell
$env:PATH = "$AngleDir;$env:PATH"
.\tools\pc_render\bin\views.exe   <assets_dir> <out_dir>
.\tools\pc_render\bin\state.exe   <assets_dir> <out_dir>
.\tools\pc_render\bin\details.exe <assets_dir> <out_dir> [max_shots] [start_shot]
python tools\pc_render\ppm2png.py <out_dir>
```

`details.c` shot order: 0-2 breasts, 3-6 neck, 7-12 legacy hand/elbow angles, 13-15 feet, 16-19 lower/crotch,
20-26 HSRTactic arm/elbow/hand, 27-32 accurate hand/elbow closeups, 33-38 knee/shoulder/full, 39-40 HSRTactic f81 full.

`viewer.exe` interactive controls: left-drag orbit, right-drag pan, wheel zoom, 1 original full, 2 nude full,
3 side-by-side, Space pause, R reset, T auto-rotate, G cycle gesture, Esc quit. The window is resizable/maximizable
(DPI-aware, 2800×1900 initial on this 3993×2496 display).

Note: the local assets folder and generated images are private (copyrighted model), never commit them.

## Shoes-only harness (v3.9.22)
`shoes.exe <assets_dir> <out_dir> [max_shot] [start_shot]` runs the same shot list as `details.c` but uses
`draw_gl_set_outfit(gl,1,0,0)` (only shoes hidden). New shots after index 19 include
`idle_crotch_under_back` and `idle_hips_back`. Rebuild with `build.ps1` after engine changes.
