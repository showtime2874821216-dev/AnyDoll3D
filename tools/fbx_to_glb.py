#!/usr/bin/env python3
"""
fbx_to_glb.py: One-click Blender headless converter for FBX / OBJ / BLEND -> GLB 2.0
ready to drag-and-drop directly into AnyDoll3D on Android.

Usage:
    blender --background --python tools/fbx_to_glb.py -- input.fbx output.glb
"""
import os
import sys

def main():
    if "--" not in sys.argv:
        print("Usage: blender --background --python tools/fbx_to_glb.py -- <input.fbx|obj|blend> <output.glb>")
        sys.exit(1)
    args = sys.argv[sys.argv.index("--") + 1:]
    if len(args) < 2:
        print("Error: specify input and output paths.")
        sys.exit(1)
    src, dst = os.path.abspath(args[0]), os.path.abspath(args[1])
    ext = os.path.splitext(src)[1].lower()

    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)

    if ext == ".fbx":
        bpy.ops.import_scene.fbx(filepath=src, automatic_bone_orientation=True)
    elif ext == ".obj":
        bpy.ops.wm.obj_import(filepath=src)
    elif ext == ".blend":
        bpy.ops.wm.open_mainfile(filepath=src)
    else:
        print(f"Unsupported extension: {ext}")
        sys.exit(1)

    os.makedirs(os.path.dirname(dst), exist_ok=True)
    bpy.ops.export_scene.gltf(
        filepath=dst,
        export_format="GLB",
        export_texcoords=True,
        export_normals=True,
        export_materials="EXPORT",
        export_skins=True,
        export_morph=True,
        export_morph_normal=False,
        export_image_format="AUTO",
    )
    print(f"Exported AnyDoll3D-ready GLB: {dst}")

if __name__ == "__main__":
    main()
