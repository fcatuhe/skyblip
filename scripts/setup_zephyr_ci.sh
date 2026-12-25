#!/usr/bin/env bash
set -euo pipefail

mode=${1:-build}
case "$mode" in
  build|twister) ;;
  *) echo "usage: setup_zephyr_ci.sh [build|twister]" >&2; exit 1 ;;
esac

root=$(pwd)
venv=$root/.zephyr-venv
sdk_base=$HOME/.cache/zephyr-sdk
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

if [ ! -f "$root/zephyr/SDK_VERSION" ] || [ ! -f "$root/bootloader/mcuboot/scripts/requirements.txt" ] \
   || { wants_espressif && [ ! -d "$espressif" ]; }; then
  "$west" update --narrow --fetch-opt=--depth=1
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

if wants_espressif; then "$west" blobs fetch hal_espressif; fi

version=$(cat "$root/zephyr/SDK_VERSION")
sdk_dir=$sdk_base/zephyr-sdk-$version
toolchains=(arm-zephyr-eabi)
if [ "$mode" = build ] && wants_espressif; then toolchains+=(xtensa-espressif_esp32s3_zephyr-elf); fi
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
