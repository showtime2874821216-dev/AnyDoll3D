# AI Modular Avatar SOP (Stage 0–4)

This is the deterministic execution standard for adding a modular body part, removable accessory, or material overlay to AnyDoll3D.

Hard constraints that never change:

- Keep the v3.8.6 ankle weld: Union-Find shoe hide (`c_maxy < 0.220`), `Skn_L/R_Calf_Adv` skinning, 26-point `dyn_cpu` seam copy.
- Do not cut footwear by height or foot-bone weight.
- Do not invent skin colors; replacement anatomy uses Body_1 Zone-2 lighting.
- JNI method count and signatures in `NativeDollEngine.java` and `engine/bridge/android_jni.c` must match 100%.
- Android 15+ 16KB alignment: `-Wl,-z,max-page-size=16384`, `zipalign -f -P 16 4`, LOAD `0x4000`.
- Never commit `.apk` or `.keystore`.
- C11 `.so` may only vendor MIT / Apache-2.0 / BSD-3-Clause code.

## Stage 0 — Inspect

1. Run `python3 tools/inspect_pack_components.py <pack> -o /tmp/components.json`.
2. For every candidate accessory, confirm it is a **separate connected component** (or a dedicated mesh) whose removal leaves **zero holes** in the remaining body.
3. Record: mesh name, component ids, bbox, dominant bone, UV island, boundary edge count.
4. Reject any toggle that shares vertices with skin or clothing that must stay.

Verified Robin Category A layers (do not expose anything else until Stage 0 is repeated):

| Layer | Identification | Why it is clean |
|---|---|---|
| 光环 / 头冠 | bone `Ctr_Crown_*` on `Robin_Body_2` | Body_2 is only halo + notes |
| 音符饰品 | bone `Ctr_Note_*` | additive chest ornaments |
| 头翼 | mesh `Robin_Wing` excluding earrings | separate mesh |
| 耳环 | bone `Ctr_Earrings_*` | separate components on the wing mesh |
| 右手环 | bone `Skn_R_ShouHuan_01` | 12 isolated bead components |
| 领结 | bone `Ctr_*_BowTie_*` | small isolated neck ornaments |
| 飘带 | bone `Ctr_Tape_*` | isolated ribbon strips |

Category B: footwear uses the existing shoe component rule plus the baked bare-foot replacement.

Category C: stockings are a shader overlay, not a mesh toggle.

## Stage 1 — Classify the new part

- **Category A**: additive, independently connected, hide by component mask.
- **Category B**: occluding fitted gear. Hide the gear components, graft a watertight replacement, weld the seam at runtime from `dyn_cpu`.
- **Category C**: material overlay. Add uniforms; do not change topology.

If Category B, continue to Stage 2. Otherwise register the layer in `modular_layers.c` (`classify_point`) and add a UI label.

## Stage 2 — Bake replacement anatomy (Category B)

1. Extract the body boundary loop that remains after hiding the gear.
2. Extract the replacement mesh boundary loop.
3. Run `python3 tools/bake_modular_part.py --mesh part.obj --out engine/robin_core/<part>_data.h`.
4. The bake must use minimum-area DP loop bridging.
5. Skin the upper seam to the **actual** driving bones. For Robin calves that is `Skn_L_Calf_Adv` / `Skn_R_Calf_Adv`. For forearms, include `Skn_*_ForeArm_Twist*` / `Skn_*_Adv` if present.
6. UV unwrap must stay inside the matching skin island. Do not fill interior vertices with a single UV.
7. Verify:
   - 0 non-seam open edges
   - 100% outward normals (MMD→Robin Z flip requires winding `(i0, i2, i1)`)
   - weights sum to 1
8. Runtime: after skinning, copy seam `pos/nrm/sdir` bit-exactly from the live body `dyn_cpu`.

## Stage 3 — Shader / runtime

- Replacement anatomy uses `ROBIN_GL_FS_COMMON_A/B` and the source material UBO + albedo.
- Stockings apply on Body_1 skin legs **and** grafted bare feet, with independent left/right cuff heights.
- Left leg is armature `+X` (`Bip001 L *`); right leg is `-X`. Finger-drag in interact mode projects onto that leg axis.
- Pulled-down fabric bunches at a slightly curved elastic cuff; persist `stocking_height_l/r` with the rest of `RenderOptions`.
- Persist layer mask + stocking state in `RenderOptions` so preview and live wallpaper (including screen off/on) restore the same look.
- Do not reset action presets in `onVisibilityChanged` unless the preset actually changed.

## Stage 4 — QA before APK

1. `gcc ... engine/tests/test_engine.c` under ASan/UBSan. Expect `ALL C11 ENGINE TESTS PASSED!`.
2. Decode `Robin_Body_Map1_D` and run `tools/qa_render_macro` for:
   - sheer black 20D
   - over-knee
   - sheer white
   - accessory off
   - shoes off + stockings
   - asymmetric left/right pull-down + cuff bunching
   - shoes off + asymmetric pull, including the v3.8.9 bare-foot ankles
   in front / side / angle / bent views.
3. Confirm JNI count equality.
4. Build the APK, then `zipalign -c -P 16 4` and `llvm-readelf` LOAD `0x4000`.
5. Only then ship.

## Adding a future slot (gloves → bare hands)

1. Stage 0: prove glove components are isolated and that a hand/forearm skin mesh exists or can be grafted.
2. Stage 2: bake watertight hands with forearm twist bones.
3. Register a new Category B descriptor; do not add a one-off `if (gloves)` in `draw_gl.c`.
4. Stage 4 QA in rest, fist, and bent-elbow poses.
