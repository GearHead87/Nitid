# NVIDIA's SDK files a Nitid build needs, at the commits pinned in versions.env. Sourced (not run) by the build
# scripts (packaging/linux/build-release.sh, packaging/arch/build-source.sh), with $work set and versions.env
# loaded. Sets:
#   vfx_inc    the VFX SDK C headers (MIT): $NITID_VFX_INCLUDE_DIR, or a sparse checkout in $work
#   dlss_sdk   the DLSS SDK headers + static NGX loader (checksum checked): $NITID_DLSS_SDK_DIR, or a checkout in $work

# --- NVIDIA VFX SDK C headers (MIT), pinned commit ------------------------------------------------------
vfx_inc="${NITID_VFX_INCLUDE_DIR:-}"
if [ -z "$vfx_inc" ]; then
  maxine="$work/Maxine-VFX-SDK"
  if [ "$(git -C "$maxine" rev-parse HEAD 2>/dev/null)" != "$MAXINE_VFX_SDK_COMMIT" ]; then
    rm -rf "$maxine"
    git init -q "$maxine"
    git -C "$maxine" remote add origin https://github.com/NVIDIA-Maxine/Maxine-VFX-SDK.git
    git -C "$maxine" sparse-checkout set nvvfx/include
    git -C "$maxine" fetch -q --depth 1 --filter=blob:none origin "$MAXINE_VFX_SDK_COMMIT"
    git -C "$maxine" checkout -q FETCH_HEAD
  fi
  vfx_inc="$maxine/nvvfx/include"
fi

# --- NVIDIA DLSS SDK (headers + static NGX loader) for the DLSS module, pinned commit -----------------------
dlss_sdk="${NITID_DLSS_SDK_DIR:-}"
if [ -z "$dlss_sdk" ]; then
  dlss_sdk="$work/DLSS"
  if [ "$(git -C "$dlss_sdk" rev-parse HEAD 2>/dev/null)" != "$DLSS_SDK_COMMIT" ]; then
    rm -rf "$dlss_sdk"
    git init -q "$dlss_sdk"
    git -C "$dlss_sdk" remote add origin https://github.com/NVIDIA/DLSS.git
    git -C "$dlss_sdk" sparse-checkout set --no-cone /include/ /lib/Linux_x86_64/libnvsdk_ngx.a /LICENSE.txt
    git -C "$dlss_sdk" fetch -q --depth 1 --filter=blob:none origin "$DLSS_SDK_COMMIT"
    git -C "$dlss_sdk" checkout -q FETCH_HEAD
  fi
  echo "$DLSS_NGX_LIB_SHA256  $dlss_sdk/lib/Linux_x86_64/libnvsdk_ngx.a" | sha256sum -c --quiet - \
    || { echo "DLSS SDK: libnvsdk_ngx.a checksum mismatch" >&2; exit 1; }
fi
