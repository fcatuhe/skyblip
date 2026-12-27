#!/usr/bin/env bash
set -euo pipefail

mode=${1:-build}
shift || true
products=("$@")
case "$mode" in
  build|twister) ;;
  *) echo "usage: setup_zephyr_ci.sh [build|twister] [product...]" >&2; exit 1 ;;
esac

root=$(pwd)
venv=${SKYBLIP_VENV:-$root/.zephyr-venv}
sdk_base=${SKYBLIP_SDK_BASE:-$HOME/.cache/zephyr-sdk}
python=$venv/bin/python3
west=$venv/bin/west
espressif=$root/modules/hal/espressif

if [ ! -x "$west" ]; then
  python3 -m venv "$venv"
  "$python" -m pip install --quiet --upgrade pip west
fi

if [ ! -d "$root/.west" ]; then
  "$west" init -l "$root/firmware"
fi

wants_espressif() { grep -qs -- '- hal_espressif$' "$root/firmware/west.yml"; }
needs_espressif() {
  [ "$mode" = build ] && wants_espressif || return 1
  if [ ${#products[@]} -eq 0 ]; then return 0; fi
  local p
  for p in "${products[@]}"; do
    if grep -qs '^skyblip_product_board(.*esp32' "$root/firmware/products/$p/CMakeLists.txt" 2>/dev/null; then
      return 0
    fi
  done
  return 1
}

fetch_espressif_blobs() {
  local module_yml=$espressif/zephyr/module.yml stamp=$root/.west/skyblip-espressif-blobs.sha256 hash="" attempt
  if [ -f "$module_yml" ]; then
    hash=$(sha256sum "$module_yml" | cut -d' ' -f1)
    if [ "${SKYBLIP_UPDATE:-0}" != 1 ] && [ "$(cat "$stamp" 2>/dev/null || true)" = "$hash" ]; then return 0; fi
  fi
  for attempt in 1 2 3 4 5; do
    if "$west" blobs fetch hal_espressif; then
      if [ -n "$hash" ]; then echo "$hash" > "$stamp"; fi
      return 0
    fi
    [ "$attempt" -lt 5 ] || return 1
    echo "west blobs fetch failed (attempt $attempt/5), retrying..." >&2
    sleep "${SKYBLIP_BLOB_RETRY_DELAY:-$((attempt * 3))}"
  done
}

manifest_stamp=$root/.west/skyblip-manifest.sha256
manifest_pending=$root/.west/skyblip-manifest.pending
manifest_hash=""
if [ -f "$root/firmware/west.yml" ]; then
  manifest_hash=$(sha256sum "$root/firmware/west.yml" | cut -d' ' -f1)
fi
if [ "${SKYBLIP_UPDATE:-0}" = 1 ] \
   || [ -f "$manifest_pending" ] \
   || [ ! -f "$root/zephyr/SDK_VERSION" ] \
   || [ ! -f "$root/bootloader/mcuboot/scripts/requirements.txt" ] \
   || { wants_espressif && [ ! -d "$espressif" ]; } \
   || { [ -n "$manifest_hash" ] && [ -f "$manifest_stamp" ] && [ "$(cat "$manifest_stamp")" != "$manifest_hash" ]; }; then
  touch "$manifest_pending"
  "$west" update --narrow --fetch-opt=--depth=1
  rm -f "$manifest_pending"
  if [ -n "$manifest_hash" ]; then echo "$manifest_hash" > "$manifest_stamp"; fi
elif [ -n "$manifest_hash" ] && [ ! -f "$manifest_stamp" ]; then
  echo "$manifest_hash" > "$manifest_stamp"
fi

requirements=("$root/zephyr/scripts/requirements-base.txt" "$root/bootloader/mcuboot/scripts/requirements.txt")
if wants_espressif; then requirements+=("$espressif/zephyr/requirements.txt"); fi
req_stamp=$venv/.skyblip-req-$mode.sha256
req_hash=$(sha256sum "${requirements[@]}" | sha256sum | cut -d' ' -f1)
if [ "$(cat "$req_stamp" 2>/dev/null || true)" != "$req_hash" ]; then
  extra=()
  if [ "$mode" = twister ]; then
    extra=(colorama "ply>=3.10" "junitparser>=3.0.0" natsort)
  fi
  "$python" -m pip install --quiet "${requirements[@]/#/-r}" "${extra[@]}"
  echo "$req_hash" > "$req_stamp"
fi

if needs_espressif; then fetch_espressif_blobs; fi

version=$(cat "$root/zephyr/SDK_VERSION")
sdk_dir=$sdk_base/zephyr-sdk-$version
toolchains=(arm-zephyr-eabi)
if needs_espressif; then toolchains+=(xtensa-espressif_esp32s3_zephyr-elf); fi
missing=()
for toolchain in "${toolchains[@]}"; do
  [ -x "$sdk_dir/gnu/$toolchain/bin/$toolchain-gcc" ] || missing+=("$toolchain")
done

if [ ${#missing[@]} -gt 0 ]; then
  host=linux-$(uname -m)
  release=https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v$version
  minimal=zephyr-sdk-${version}_${host}_minimal.tar.xz
  pins=$root/firmware/zephyr-sdk.sha256
  archives=()
  [ -f "$sdk_dir/cmake/zephyr_sdk_export.cmake" ] || archives+=("$minimal")
  for toolchain in "${missing[@]}"; do archives+=("toolchain_gnu_${host}_$toolchain.tar.xz"); done
  downloads=$(mktemp -d)
  trap 'rm -rf "$downloads"' EXIT
  for archive in "${archives[@]}"; do
    awk -v name="$archive" '$2 == name' "$pins" >> "$downloads/expected.sum"
  done
  [ "$(wc -l < "$downloads/expected.sum")" = ${#archives[@]} ] \
    || { echo "FAIL: $pins does not pin ${archives[*]} (update it for SDK $version)" >&2; exit 1; }
  for archive in "${archives[@]}"; do
    curl -fsSL -o "$downloads/$archive" "$release/$archive"
  done
  (cd "$downloads" && sha256sum -c expected.sum)
  mkdir -p "$sdk_dir/gnu"
  for archive in "${archives[@]}"; do
    if [ "$archive" = "$minimal" ]; then
      tar -xf "$downloads/$archive" -C "$sdk_base"
    else
      tar -xf "$downloads/$archive" -C "$sdk_dir/gnu"
    fi
  done
fi

cmake -P "$sdk_dir/cmake/zephyr_sdk_export.cmake" >/dev/null

if [ -n "${CCACHE_DIR:-}" ]; then
  mkdir -p "$CCACHE_DIR"
  ccache -M "${CCACHE_MAXSIZE:-1G}" >/dev/null
fi

if [ -n "${GITHUB_PATH:-}" ]; then
  echo "$venv/bin" >> "$GITHUB_PATH"
fi
if [ -n "${GITHUB_ENV:-}" ]; then
  echo "ZEPHYR_BASE=$root/zephyr" >> "$GITHUB_ENV"
  echo "ZEPHYR_SDK_INSTALL_DIR=$sdk_dir" >> "$GITHUB_ENV"
  echo "ZEPHYR_TOOLCHAIN_VARIANT=zephyr" >> "$GITHUB_ENV"
fi
