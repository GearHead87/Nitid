#!/usr/bin/env bash
# Builds the libraries a Nitid release bundles, from source, into $DEPS_PREFIX:
#   FFmpeg (LGPL, shared, NVDEC on, decoding plus NVENC encoding and the MKV / MP4 / MOV muxers), SDL3, libass with
#   FriBidi and HarfBuzz (subtitles), SoundTouch (playback speed), Qt (LGPL,
#   for nitid-qt: Gui, Qml, Quick, Quick Controls, Wayland and xcb, Vulkan, no OpenGL), plus build-only
#   nv-codec-headers and CLI11.
# Distros ship different FFmpeg versions, so a release that linked the system FFmpeg would only run on one
# distro. Re-running skips what is already built (a stamp records the versions), so CI can cache $DEPS_PREFIX.
#
#   packaging/linux/build-deps.sh <work dir> [deps prefix]     (default prefix: <work dir>/deps)
set -euo pipefail

source "$(dirname "$0")/versions.env"

work=$(realpath -m "${1:?usage: build-deps.sh <work dir> [deps prefix]}")
prefix=$(realpath -m "${2:-$work/deps}")
jobs=${JOBS:-$(nproc)}
stamp="$prefix/.nitid-deps-$DEPS_STAMP"
qt_stamp="$prefix/.nitid-qt-$QT_STAMP"
mkdir -p "$work/src" "$prefix"

fetch() {  # url sha256 -> unpacked dir in $work/src
  local url=$1 sha=$2 file="$work/src/$(basename "$1")"
  [ -f "$file" ] || curl -fL --retry 3 -o "$file" "$url"
  echo "$sha  $file" | sha256sum -c --quiet -
  tar -xf "$file" -C "$work/src"
}

build_main() {

echo ">> nv-codec-headers $NV_CODEC_HEADERS_VERSION"
fetch "https://github.com/FFmpeg/nv-codec-headers/releases/download/n$NV_CODEC_HEADERS_VERSION/nv-codec-headers-$NV_CODEC_HEADERS_VERSION.tar.gz" "$NV_CODEC_HEADERS_SHA256"
make -C "$work/src/nv-codec-headers-$NV_CODEC_HEADERS_VERSION" PREFIX="$prefix" install >/dev/null

echo ">> FFmpeg $FFMPEG_VERSION"
fetch "https://ffmpeg.org/releases/ffmpeg-$FFMPEG_VERSION.tar.xz" "$FFMPEG_SHA256"
(
  cd "$work/src/ffmpeg-$FFMPEG_VERSION"
  # LGPL build (no --enable-gpl/nonfree). Nothing is autodetected, so the libraries depend only on glibc and
  # zlib; NVIDIA's libcuda/libnvcuvid/libnvidia-encode are opened at run time by FFmpeg itself (ffnvcodec).
  # Encoding (0.8: nitid-cli export, recording): only NVENC (H.264, HEVC, AV1) and the MKV / MP4 / MOV muxers.
  PKG_CONFIG_PATH="$prefix/lib/pkgconfig" ./configure \
    --prefix="$prefix" --enable-shared --disable-static \
    --disable-programs --disable-doc --disable-autodetect \
    --disable-avdevice --disable-avfilter --disable-encoders --disable-muxers --disable-devices \
    --disable-network --enable-zlib \
    --enable-ffnvcodec --enable-nvdec --enable-cuvid --enable-nvenc \
    --enable-encoder=h264_nvenc,hevc_nvenc,av1_nvenc --enable-muxer=matroska,mp4,mov \
    > "$work/ffmpeg-configure.log"
  make -j"$jobs" >/dev/null
  make install >/dev/null
)

echo ">> SDL $SDL3_VERSION"
fetch "https://github.com/libsdl-org/SDL/releases/download/release-$SDL3_VERSION/SDL3-$SDL3_VERSION.tar.gz" "$SDL3_SHA256"
cmake -S "$work/src/SDL3-$SDL3_VERSION" -B "$work/sdl-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TESTS=OFF \
  -DSDL_EXAMPLES=OFF -DSDL_INSTALL_DOCS=OFF > "$work/sdl-configure.log"
cmake --build "$work/sdl-build" -j"$jobs" > /dev/null
cmake --install "$work/sdl-build" > /dev/null

echo ">> CLI11 $CLI11_VERSION (header only)"
fetch "https://github.com/CLIUtils/CLI11/archive/refs/tags/v$CLI11_VERSION.tar.gz" "$CLI11_SHA256"
cmake -S "$work/src/CLI11-$CLI11_VERSION" -B "$work/cli11-build" -G Ninja -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DCLI11_BUILD_TESTS=OFF -DCLI11_BUILD_EXAMPLES=OFF -DCLI11_BUILD_DOCS=OFF > /dev/null
cmake --install "$work/cli11-build" > /dev/null

# Subtitles: FriBidi, HarfBuzz (no GLib / ICU / Cairo; FreeType from the host), libass (fontconfig from the host).
echo ">> FriBidi $FRIBIDI_VERSION"
fetch "https://github.com/fribidi/fribidi/releases/download/v$FRIBIDI_VERSION/fribidi-$FRIBIDI_VERSION.tar.xz" "$FRIBIDI_SHA256"
PKG_CONFIG_PATH="$prefix/lib/pkgconfig" meson setup "$work/fribidi-build" "$work/src/fribidi-$FRIBIDI_VERSION" --prefix="$prefix" \
  --libdir=lib --buildtype=release -Ddocs=false -Dbin=false -Dtests=false > "$work/fribidi-configure.log"
ninja -C "$work/fribidi-build" install > /dev/null
echo ">> HarfBuzz $HARFBUZZ_VERSION"
fetch "https://github.com/harfbuzz/harfbuzz/releases/download/$HARFBUZZ_VERSION/harfbuzz-$HARFBUZZ_VERSION.tar.xz" "$HARFBUZZ_SHA256"
PKG_CONFIG_PATH="$prefix/lib/pkgconfig" meson setup "$work/hb-build" "$work/src/harfbuzz-$HARFBUZZ_VERSION" --prefix="$prefix" \
  --libdir=lib --buildtype=release -Dglib=disabled -Dgobject=disabled -Dcairo=disabled -Dicu=disabled -Dfreetype=enabled \
  -Dchafa=disabled -Dtests=disabled -Ddocs=disabled -Dutilities=disabled -Dintrospection=disabled -Dbenchmark=disabled \
  > "$work/harfbuzz-configure.log"
ninja -C "$work/hb-build" install > /dev/null
echo ">> libass $LIBASS_VERSION"
fetch "https://github.com/libass/libass/releases/download/$LIBASS_VERSION/libass-$LIBASS_VERSION.tar.xz" "$LIBASS_SHA256"
(
  cd "$work/src/libass-$LIBASS_VERSION"
  PKG_CONFIG_PATH="$prefix/lib/pkgconfig" ./configure --prefix="$prefix" --libdir="$prefix/lib" --enable-shared --disable-static \
    --disable-asm --disable-libunibreak --enable-fontconfig --disable-require-system-font-provider > "$work/libass-configure.log"
  make -j"$jobs" > /dev/null
  make install > /dev/null
)

# Playback speed: SoundTouch (float samples, no command line tool).
echo ">> SoundTouch $SOUNDTOUCH_VERSION"
fetch "https://www.surina.net/soundtouch/soundtouch-$SOUNDTOUCH_VERSION.tar.gz" "$SOUNDTOUCH_SHA256"
cmake -S "$work/src/soundtouch" -B "$work/soundtouch-build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DCMAKE_INSTALL_LIBDIR=lib -DBUILD_SHARED_LIBS=ON -DSOUNDSTRETCH=OFF -DOPENMP=OFF > "$work/soundtouch-configure.log"
cmake --build "$work/soundtouch-build" -j"$jobs" > /dev/null
cmake --install "$work/soundtouch-build" > /dev/null

# License texts shipped in the tarball (share/doc/nitid/licenses).
lic="$prefix/share/licenses"
mkdir -p "$lic/FFmpeg" "$lic/SDL3" "$lic/CLI11" "$lic/nv-codec-headers" "$lic/libass" "$lic/FriBidi" "$lic/HarfBuzz"
cp "$work/src/libass-$LIBASS_VERSION/COPYING" "$lic/libass/"
mkdir -p "$lic/SoundTouch" && cp "$work/src/soundtouch/COPYING.TXT" "$lic/SoundTouch/"
cp "$work/src/fribidi-$FRIBIDI_VERSION/COPYING" "$lic/FriBidi/"
cp "$work/src/harfbuzz-$HARFBUZZ_VERSION/COPYING" "$lic/HarfBuzz/"
cp "$work/src/ffmpeg-$FFMPEG_VERSION/"{LICENSE.md,COPYING.LGPLv2.1} "$lic/FFmpeg/"
cp "$work/src/SDL3-$SDL3_VERSION/LICENSE.txt" "$lic/SDL3/"
cp "$work/src/CLI11-$CLI11_VERSION/LICENSE" "$lic/CLI11/"
sed -n '1,26p' "$work/src/nv-codec-headers-$NV_CODEC_HEADERS_VERSION/include/ffnvcodec/dynlink_loader.h" > "$lic/nv-codec-headers/LICENSE-header.txt"

rm -rf "$work/sdl-build" "$work/cli11-build" "$work/fribidi-build" "$work/hb-build" "$work/soundtouch-build" "$work/src"/*/   # keep the downloads, drop build trees
rm -f "$prefix"/.nitid-deps-*
touch "$stamp"
}

# Qt: only what nitid-qt uses. Vulkan for rendering (no OpenGL), Wayland and xcb windows, D-Bus loaded at run time;
# its own HarfBuzz / PNG / PCRE2 / double-conversion; from the host only fontconfig + freetype, xkbcommon, the
# Wayland client libraries and (X11 sessions) the xcb libraries. Plugins and QML modules under lib/qt6/.
build_qt() {
  local qtsrc="https://download.qt.io/official_releases/qt/${QT_VERSION%.*}/$QT_VERSION/submodules"
  local m
  rm -rf "$work/qt-build"  # a failed earlier configure leaves cached test results behind
  for m in qtbase:$QTBASE_SHA256 qtshadertools:$QTSHADERTOOLS_SHA256 qtdeclarative:$QTDECLARATIVE_SHA256 qtwayland:$QTWAYLAND_SHA256; do
    fetch "$qtsrc/${m%%:*}-everywhere-src-$QT_VERSION.tar.xz" "${m#*:}"
  done
  echo ">> Qt $QT_VERSION: qtbase"
  cmake -S "$work/src/qtbase-everywhere-src-$QT_VERSION" -B "$work/qt-build/qtbase" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$prefix" -DINSTALL_LIBDIR=lib -DINSTALL_INCLUDEDIR=include/qt6 -DINSTALL_ARCHDATADIR=lib/qt6 \
    -DINSTALL_PLUGINSDIR=lib/qt6/plugins -DINSTALL_QMLDIR=lib/qt6/qml -DINSTALL_LIBEXECDIR=lib/qt6/libexec \
    -DINSTALL_MKSPECSDIR=lib/qt6/mkspecs -DINSTALL_DATADIR=share/qt6 -DINSTALL_DOCDIR=share/doc/qt6 \
    -DQT_BUILD_EXAMPLES=OFF -DQT_BUILD_TESTS=OFF -DBUILD_SHARED_LIBS=ON \
    -DFEATURE_opengl=OFF -DFEATURE_vulkan=ON -DFEATURE_widgets=OFF -DFEATURE_sql=OFF -DFEATURE_printsupport=OFF \
    -DFEATURE_xcb=ON -DFEATURE_xkbcommon=ON -DFEATURE_fontconfig=ON -DFEATURE_system_freetype=ON \
    -DFEATURE_system_harfbuzz=OFF -DFEATURE_system_png=OFF -DFEATURE_system_jpeg=OFF -DFEATURE_system_pcre2=OFF \
    -DFEATURE_system_doubleconversion=OFF -DFEATURE_system_zlib=ON -DFEATURE_glib=OFF -DFEATURE_icu=OFF \
    -DFEATURE_openssl=OFF -DFEATURE_libproxy=OFF -DFEATURE_gssapi=OFF -DFEATURE_zstd=OFF -DFEATURE_brotli=OFF \
    -DFEATURE_libudev=OFF -DFEATURE_evdev=OFF -DFEATURE_libinput=OFF -DFEATURE_tslib=OFF -DFEATURE_mtdev=OFF \
    -DFEATURE_eglfs=OFF -DFEATURE_linuxfb=OFF -DFEATURE_vnc=OFF -DFEATURE_sessionmanager=OFF \
    -DFEATURE_dbus=ON -DFEATURE_dbus_linked=OFF > "$work/qtbase-configure.log"
  cmake --build "$work/qt-build/qtbase" -j"$jobs" > /dev/null
  cmake --install "$work/qt-build/qtbase" > /dev/null
  for m in qtshadertools qtdeclarative qtwayland; do
    echo ">> Qt $QT_VERSION: $m"
    cmake -S "$work/src/$m-everywhere-src-$QT_VERSION" -B "$work/qt-build/$m" -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_PREFIX_PATH="$prefix" -DQT_BUILD_EXAMPLES=OFF -DQT_BUILD_TESTS=OFF > "$work/$m-configure.log"
    cmake --build "$work/qt-build/$m" -j"$jobs" > /dev/null
    cmake --install "$work/qt-build/$m" > /dev/null
  done
  # Licenses: Qt is LGPL-3.0 (used as shared libraries); each module's LICENSES folder also covers the third-party
  # code it bundles (HarfBuzz, PCRE2, ...).
  for m in qtbase qtdeclarative qtwayland; do
    mkdir -p "$prefix/share/licenses/Qt/$m"
    cp "$work/src/$m-everywhere-src-$QT_VERSION/LICENSES/"* "$prefix/share/licenses/Qt/$m/"
  done
  rm -rf "$work/qt-build" "$work/src"/qt*-everywhere-src-*/
  rm -f "$prefix"/.nitid-qt-*
  touch "$qt_stamp"
}

if [ -f "$stamp" ]; then echo ">> FFmpeg / SDL3 / CLI11 already built ($stamp)"; else build_main; fi
if [ -f "$qt_stamp" ]; then echo ">> Qt already built ($qt_stamp)"; else build_qt; fi
echo ">> dependencies ready in $prefix"
