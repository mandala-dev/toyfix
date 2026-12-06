#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."
: "${ANDROID_HOME:?Set ANDROID_HOME to the Android SDK directory}"
: "${JAVA_HOME:?Set JAVA_HOME to a JDK 17 installation}"
: "${TOYFIX_SDL_SOURCE:?Set TOYFIX_SDL_SOURCE to the SDL3 source directory}"
export PATH="$JAVA_HOME/bin:$PATH"

ndk="$ANDROID_HOME/ndk/28.2.13676358"
tools="$ANDROID_HOME/build-tools/35.0.0"
platform="$ANDROID_HOME/platforms/android-35/android.jar"
native="$PWD/build/clang/android-arm64"
out="$PWD/build/android"
mkdir -p "$out" build/tmp
work=$(mktemp -d "$PWD/build/tmp/android-apk.XXXXXX")
trap 'rm -rf "$work"' EXIT

cmake -S . -B "$native" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 -DANDROID_STL=c++_static \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
    -DTOYFIX_SDL_SOURCE="$TOYFIX_SDL_SOURCE" -DSDL_SHARED=ON -DSDL_STATIC=OFF \
    -DSDL_ANDROID_JAR=OFF -DSDL_TEST_LIBRARY=OFF
cmake --build "$native" --target toyfix --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"

assets="$work/assets/toyfix"
mkdir -p "$assets/templates" "$assets/examples/textures" "$work/classes" "$work/dex"
cp -R "$native"/{fonts,docs} "$assets/"
mkdir -p "$assets/materials" "$assets/examples/looks"
cp materials/*.mat materials/*.shader "$assets/materials/"
cp examples/looks/tv-noise.shader "$assets/examples/looks/"
cp -R "$native"/templates/{empty.toyfix,studio-stool.toyfix*,zombie.toyfix*,textures} "$assets/templates/"
cp examples/startup-chair.toyfix* examples/{crt-test-card,crt-signal}.shader "$assets/examples/"
cp examples/textures/{peeling-paint,zombie-diffuse}.ppm "$assets/examples/textures/"

javac -source 8 -target 8 -bootclasspath "$platform" -d "$work/classes" \
    "$TOYFIX_SDL_SOURCE"/android-project/app/src/main/java/org/libsdl/app/*.java android/ToyFixActivity.java
jar cf "$work/classes.jar" -C "$work/classes" .
"$tools/d8" --min-api 26 --lib "$platform" --output "$work/dex" "$work/classes.jar"
"$tools/aapt2" link -I "$platform" --manifest android/AndroidManifest.xml \
    -A "$work/assets" -o "$work/base.apk"

strip=("$ndk"/toolchains/llvm/prebuilt/*/bin/llvm-strip)
for lib in "$native/libtoyfix.so" "$native/sdl/libSDL3.so"; do
    "${strip[0]}" --strip-unneeded -o "$work/$(basename "$lib")" "$lib"
done
python3 - "$work" <<'PY'
from pathlib import Path
from sys import argv
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED
work = Path(argv[1])
with ZipFile(work / "base.apk", "a") as apk:
    apk.write(work / "dex/classes.dex", "classes.dex", ZIP_DEFLATED)
    for name in ("libSDL3.so", "libtoyfix.so"):
        apk.write(work / name, "lib/arm64-v8a/" + name, ZIP_STORED)
PY
"$tools/zipalign" -P 16 -f 4 "$work/base.apk" "$work/aligned.apk"
key="${ANDROID_USER_HOME:-$HOME/.android}/debug.keystore"
if [[ ! -e "$key" ]]; then
    (umask 077
     mkdir -p "$(dirname "$key")"
     keytool -genkeypair -keystore "$key" -storepass android -keypass android \
         -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 \
         -dname "CN=Android Debug,O=Android,C=US")
fi
"$tools/apksigner" sign --ks "$key" --ks-key-alias androiddebugkey \
    --ks-pass pass:android --key-pass pass:android --out "$work/signed.apk" "$work/aligned.apk"
"$tools/apksigner" verify --verbose "$work/signed.apk"
"$tools/zipalign" -c -P 16 4 "$work/signed.apk"
mv "$work/signed.apk" "$out/toyfix-arm64-debug.apk"
echo "$out/toyfix-arm64-debug.apk"
