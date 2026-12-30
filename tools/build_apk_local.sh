#!/usr/bin/env bash
# Fast deterministic local APK builder using Android NDK r27c + SDK 35 build-tools (zero Gradle overhead).
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
SDK_DIR="${ANDROID_HOME:-/opt/android-sdk}"
NDK_DIR="${ANDROID_NDK_HOME:-$SDK_DIR/ndk/27.2.12479018}"
BUILD_TOOLS="${BUILD_TOOLS:-$SDK_DIR/build-tools/35.0.0}"
PLATFORM_JAR="$SDK_DIR/platforms/android-35/android.jar"
OUT_DIR="${1:-$ROOT_DIR/dist}"
WORK_DIR="${WORK_DIR:-/tmp/anydoll3d_apk_build}"

mkdir -p "$OUT_DIR" "$WORK_DIR/res_compiled" "$WORK_DIR/gen" "$WORK_DIR/classes" "$WORK_DIR/dex" "$WORK_DIR/apk_root/lib/arm64-v8a"

echo "[1/6] Compiling libanydoll_core.so (arm64-v8a, C11, -O3)..."
CLANG="$NDK_DIR/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android26-clang"
STRIP="$NDK_DIR/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
"$CLANG" -std=c11 -O3 -fPIC -shared -ffast-math -Wall -Wextra -Wno-unused-function -Wno-misleading-indentation \
  -I"$ROOT_DIR/engine/robin_core" -I"$ROOT_DIR/engine/universal" -I"$ROOT_DIR/engine/bridge" \
  "$ROOT_DIR/engine/robin_core/body.c" \
  "$ROOT_DIR/engine/robin_core/geom.c" \
  "$ROOT_DIR/engine/robin_core/live_app.c" \
  "$ROOT_DIR/engine/robin_core/motion.c" \
  "$ROOT_DIR/engine/robin_core/motion_ik.c" \
  "$ROOT_DIR/engine/robin_core/motion_layers.c" \
  "$ROOT_DIR/engine/robin_core/motion_spring.c" \
  "$ROOT_DIR/engine/robin_core/pupil.c" \
  "$ROOT_DIR/engine/robin_core/skirt_touch.c" \
  "$ROOT_DIR/engine/robin_core/draw_gl.c" \
  "$ROOT_DIR/engine/universal/uni_retarget.c" \
  "$ROOT_DIR/engine/universal/uni_spring.c" \
  "$ROOT_DIR/engine/universal/glb_vrm_loader.c" \
  "$ROOT_DIR/engine/universal/pmx_loader.c" \
  "$ROOT_DIR/engine/universal/vmd_loader.c" \
  "$ROOT_DIR/engine/universal/uni_motion_lib.c" \
  "$ROOT_DIR/engine/universal/anydoll_demo.c" \
  "$ROOT_DIR/engine/universal/uni_gl.c" \
  "$ROOT_DIR/engine/bridge/anydoll_engine.c" \
  "$ROOT_DIR/engine/bridge/android_jni.c" \
  -Wl,-z,max-page-size=16384 -lGLESv3 -lEGL -llog -lm \
  -o "$WORK_DIR/apk_root/lib/arm64-v8a/libanydoll_core.so"
"$STRIP" --strip-unneeded "$WORK_DIR/apk_root/lib/arm64-v8a/libanydoll_core.so"

echo "[2/6] Compiling Android resources with aapt2..."
"$BUILD_TOOLS/aapt2" compile --dir "$ROOT_DIR/android/app/src/main/res" -o "$WORK_DIR/res_compiled/res.zip"
ASSETS_ARGS=()
if [ -d "$ROOT_DIR/android/app/src/main/assets" ]; then
  ASSETS_ARGS=(-A "$ROOT_DIR/android/app/src/main/assets" -0 .zip)
fi
VER_CODE="$(awk '/versionCode/{print $2; exit}' "$ROOT_DIR/android/app/build.gradle" || echo 74)"
VER_NAME="$(awk -F\" '/versionName/{print $2; exit}' "$ROOT_DIR/android/app/build.gradle" || echo 3.9.92)"
[ -n "$VER_CODE" ] || VER_CODE="74"
[ -n "$VER_NAME" ] || VER_NAME="3.9.92"
"$BUILD_TOOLS/aapt2" link \
  -I "$PLATFORM_JAR" \
  --manifest "$ROOT_DIR/android/app/src/main/AndroidManifest.xml" \
  --java "$WORK_DIR/gen" \
  --min-sdk-version 26 \
  --target-sdk-version 35 \
  --version-code "$VER_CODE" \
  --version-name "$VER_NAME" \
  "${ASSETS_ARGS[@]}" \
  -o "$WORK_DIR/base.apk" \
  "$WORK_DIR/res_compiled/res.zip"

echo "[3/6] Compiling Java sources (JDK 17 bytecode)..."
XPOSED_CP=""
XPOSED_D8_LIB=()
if [ -d "$ROOT_DIR/android/xposed-api/src/main/java" ]; then
  rm -rf "$WORK_DIR/xposed_stub_classes" "$WORK_DIR/xposed_api_stub.jar"
  mkdir -p "$WORK_DIR/xposed_stub_classes"
  mapfile -t XPOSED_SRCS < <(find "$ROOT_DIR/android/xposed-api/src/main/java" -name "*.java")
  javac --release 17 -d "$WORK_DIR/xposed_stub_classes" "${XPOSED_SRCS[@]}"
  jar cf "$WORK_DIR/xposed_api_stub.jar" -C "$WORK_DIR/xposed_stub_classes" .
  XPOSED_CP=":$WORK_DIR/xposed_api_stub.jar"
  XPOSED_D8_LIB=(--lib "$WORK_DIR/xposed_api_stub.jar")
fi
mapfile -t JAVA_SRCS < <(find "$ROOT_DIR/android/app/src/main/java" "$WORK_DIR/gen" -name "*.java")
javac --release 17 -cp "$PLATFORM_JAR$XPOSED_CP" -d "$WORK_DIR/classes" "${JAVA_SRCS[@]}"

echo "[4/6] Dexing with d8..."
"$BUILD_TOOLS/d8" --min-api 26 --lib "$PLATFORM_JAR" "${XPOSED_D8_LIB[@]}" --output "$WORK_DIR/dex" $(find "$WORK_DIR/classes" -name "*.class")

echo "[5/6] Packaging APK with native arm64-v8a library..."
cp "$WORK_DIR/base.apk" "$WORK_DIR/unaligned.apk"
(cd "$WORK_DIR/dex" && zip -q "$WORK_DIR/unaligned.apk" classes.dex)
(cd "$WORK_DIR/apk_root" && zip -q -0 "$WORK_DIR/unaligned.apk" lib/arm64-v8a/libanydoll_core.so)

echo "[6/6] Zipaligning (16KB .so aligned for Android 15+) and signing APK..."
KEYSTORE="${KEYSTORE_PATH:-$ROOT_DIR/android/anydoll_debug.keystore}"
if [ ! -f "$KEYSTORE" ]; then
  keytool -genkeypair -v -keystore "$KEYSTORE" -storepass android -alias androiddebugkey \
    -keypass android -keyalg RSA -keysize 2048 -validity 10000 \
    -dname "CN=AnyDoll3D,O=AnyDoll3D,C=CN" >/dev/null 2>&1
fi
"$BUILD_TOOLS/zipalign" -f -P 16 4 "$WORK_DIR/unaligned.apk" "$WORK_DIR/aligned.apk"
APK_OUT="$OUT_DIR/AnyDoll3D_v3.8.9_arm64_debug.apk"
"$BUILD_TOOLS/apksigner" sign --ks "$KEYSTORE" --ks-pass pass:android --key-pass pass:android \
  --ks-key-alias androiddebugkey --out "$APK_OUT" "$WORK_DIR/aligned.apk"
"$BUILD_TOOLS/apksigner" verify --verbose "$APK_OUT"
ls -lh "$APK_OUT"
