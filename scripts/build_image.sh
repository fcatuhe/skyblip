#!/usr/bin/env bash
set -euo pipefail

product=${1:?usage: build_image.sh <product> <signing-key.pem> [public-key.pem]}
key=${2:?usage: build_image.sh <product> <signing-key.pem> [public-key.pem]}
public_key=${3:-}
slug=${product//_/-}
channel=${SKYBLIP_CHANNEL:-development}

tree=${SKYBLIP_TREE:-$(git -C "$(dirname "$0")" rev-parse --show-toplevel)}
python=${PYTHON:-python3}
west=${WEST:-west}
firmware=$tree/firmware
build=$firmware/build/image/$product
app=$build/$product/zephyr
hub_image=$firmware/hardware/parts/bhi260/firmware/BHI260AP.fw
out=$firmware/build/out
topdir=$(cd "$firmware" && "$west" topdir)
imgtool=$topdir/bootloader/mcuboot/scripts/imgtool.py
export ZEPHYR_BASE=${ZEPHYR_BASE:-$topdir/zephyr}

main() {
  case "$channel" in
    development|production) ;;
    *) echo "FAIL: SKYBLIP_CHANNEL is $channel, not development or production"; exit 1 ;;
  esac
  test -f "$key" || { echo "FAIL: no signing key at $key"; exit 1; }
  if [ -n "$public_key" ]; then
    test -f "$public_key" || { echo "FAIL: no public key at $public_key"; exit 1; }
  fi

  local version full_size
  version=$(image_version)
  board=$(declared_board)
  echo "== building $product $version, $channel ($(git -C "$tree" rev-parse --short HEAD))"
  build_image "$version" "$build" y "${SKYBLIP_PRISTINE:-0}"
  assert_version_stamped "$version" "$app"
  if [ -n "$public_key" ]; then assert_signed_by "$public_key" "$app"; fi
  assert_downgrade_rule "$build" "$app"
  assert_bootloader_keys "$build"
  if has_hub; then
    "$python" "$tree/scripts/check_imu_image.py" "$app/zephyr.signed.bin" "$hub_image" full
  fi
  for image in "$app/zephyr.signed.bin" "$app/zephyr.signed.confirmed.bin"; do
    "$python" "$tree/scripts/check_image_product.py" "$image" "$product"
  done
  assert_confirmed_image_differs
  "$python" "$tree/scripts/size_check.py" "$app/zephyr.elf"
  full_size=$(stat -c %s "$app/zephyr.signed.bin")
  stage_artifacts "$version"

  if has_hub; then
    build_image "$version" "$build" n 0
    assert_version_stamped "$version" "$app"
    if [ -n "$public_key" ]; then assert_signed_by "$public_key" "$app"; fi
    assert_downgrade_rule "$build" "$app"
    "$python" "$tree/scripts/check_imu_image.py" "$app/zephyr.signed.bin" "$hub_image" base
    "$python" "$tree/scripts/check_image_product.py" "$app/zephyr.signed.bin" "$product"
    cp "$app/zephyr.signed.bin" "$out/$slug.signed.bin"
    echo "base image: $(stat -c %s "$out/$slug.signed.bin") B over the air, full: $full_size B"
  else
    echo "image: $full_size B over the air"
  fi
}

image_version() {
  local file=$firmware/VERSION link=$firmware/products/$product/VERSION triple build major minor patch
  test -f "$firmware/products/$product/CMakeLists.txt" || { echo "FAIL: no such product: $product" >&2; exit 1; }
  test "$(realpath "$link" 2>/dev/null)" = "$(realpath "$file")" \
    || { echo "FAIL: $link is not a link to firmware/VERSION" >&2; exit 1; }
  if [ "$(git -C "$tree" rev-parse --is-shallow-repository)" = true ]; then
    echo "FAIL: shallow clone, the commit count would be wrong (checkout with fetch-depth: 0)" >&2
    exit 1
  fi
  triple=$(ruby "$(dirname "$0")/firmware_tree.rb" version "$firmware") || exit 1
  build=$(git -C "$tree" rev-list --count HEAD)
  IFS=. read -r major minor patch <<< "$triple"
  if [ "$major" -gt 9 ] || [ "$minor" -gt 99 ] || [ "$patch" -gt 99 ] || [ "$build" -gt 99999 ]; then
    echo "FAIL: $triple+$build is wider than 9.99.99+99999, the widest version the update frame fits" >&2
    exit 1
  fi
  echo "$triple+$build"
}

declared_board() {
  local declared
  declared=$(sed -n 's/^skyblip_product_board(\(.*\))$/\1/p' \
             "$firmware/products/$product/CMakeLists.txt")
  test -n "$declared" || { echo "FAIL: $product declares no board" >&2; exit 1; }
  echo "$declared"
}

has_hub() {
  grep -q '^CONFIG_SKYBLIP_IMU_IMAGE=y' "$firmware/products/$product/prj.conf"
}

build_image() {
  local version=$1 dir=$2 linked=$3 pristine=${4:-0} conf=$firmware/build-conf
  mkdir -p "$conf"
  echo "SB_CONFIG_BOOT_SIGNATURE_KEY_FILE=\"$(bootloader_key_files)\"" > "$conf/signing.conf"
  echo "CONFIG_MCUBOOT_IMGTOOL_SIGN_VERSION=\"$version\"" > "$conf/version.conf"
  local release=$firmware/products/common/release
  local app_conf=$conf/version.conf
  local mcuboot_conf=$firmware/products/$product/sysbuild/mcuboot.conf
  if [ "$channel" = production ]; then
    app_conf="$app_conf;$release/app.conf"
    mcuboot_conf="$mcuboot_conf;$release/mcuboot.conf"
  fi

  local hub_flag=()
  if has_hub; then hub_flag=(-DSB_CONFIG_SKYBLIP_IMU_IMAGE_LINKED="$linked"); fi

  if [ "$pristine" = 1 ]; then rm -rf "$dir"; fi
  drop_build_of_moved_sdk "$dir"
  (cd "$firmware" && "$west" build -b "$board" -d "$dir" "products/$product" --sysbuild \
    -- -DSB_EXTRA_CONF_FILE="$conf/signing.conf" \
       -D"${product}"_EXTRA_CONF_FILE="$app_conf" \
       -Dmcuboot_EXTRA_CONF_FILE="$mcuboot_conf" \
       "${hub_flag[@]}")
}

bootloader_key_files() {
  if [ "$channel" = production ]; then
    realpath "$key"
  else
    echo "$(realpath "$key"),$firmware/keys/production.pub.pem"
  fi
}

assert_bootloader_keys() {
  local dir=$1 signing=$firmware/build-conf/signing.pub.pem trusted
  "$python" "$imgtool" getpub -k "$key" -e pem > "$signing"
  trusted=("$signing")
  [ "$channel" = production ] || trusted+=("$firmware/keys/production.pub.pem")
  "$python" "$tree/scripts/check_bootloader_keys.py" "$dir/mcuboot/zephyr/zephyr.bin" "${trusted[@]}"
}

drop_build_of_moved_sdk() {
  local dir=$1 cache=$1/$product/CMakeCache.txt sdk
  [ -f "$cache" ] || return 0
  sdk=$(sed -n 's/^ZEPHYR_SDK_INSTALL_DIR:PATH=//p' "$cache")
  if [ -n "$sdk" ] && [ ! -d "$sdk" ]; then
    echo "== the last build used the SDK at $sdk, which is gone: building pristine"
    rm -rf "$dir"
  fi
}

assert_version_stamped() {
  local version=$1 image=$2 stamped
  stamped=$("$python" "$imgtool" verify "$image/zephyr.signed.bin" | sed -n 's/^Image version: //p')
  test "$stamped" = "$version" \
    || { echo "FAIL: signed ${stamped:-nothing}, expected $version"; exit 1; }
}

assert_downgrade_rule() {
  local dir=$1 image=$2 in_bootloader in_app expected=n
  [ "$channel" = production ] && expected=y
  in_bootloader=$(sed -n 's/^CONFIG_MCUBOOT_DOWNGRADE_PREVENTION=//p' "$dir/mcuboot/zephyr/.config")
  in_app=$(sed -n 's/^CONFIG_MCUBOOT_BOOTLOADER_NO_DOWNGRADE=//p' "$image/.config")
  test "${in_bootloader:-n}" = "$expected" && test "${in_app:-n}" = "$expected" \
    || { echo "FAIL: $channel wants downgrade prevention $expected in $dir, MCUboot has ${in_bootloader:-n}, the app ${in_app:-n}"; exit 1; }
  echo "downgrade prevention in $dir: $expected ($channel)"
}

assert_signed_by() {
  "$python" "$imgtool" verify -k "$1" "$2/zephyr.signed.bin" >/dev/null \
    || { echo "FAIL: $2/zephyr.signed.bin does not verify against $1"; exit 1; }
  echo "$2/zephyr.signed.bin: signed by the key in $1"
}

is_esp32() {
  grep -q '^CONFIG_SOC_FAMILY_ESPRESSIF_ESP32=y' "$app/.config"
}

assert_confirmed_image_differs() {
  if is_esp32; then
    test -f "$app/zephyr.signed.confirmed.bin" \
      || { echo "FAIL: no confirmed image, is CONFIG_MCUBOOT_GENERATE_CONFIRMED_IMAGE still y?"; exit 1; }
    ! cmp -s "$app/zephyr.signed.bin" "$app/zephyr.signed.confirmed.bin" \
      || { echo "FAIL: the confirmed image is byte-identical to the unconfirmed one"; exit 1; }
    return
  fi
  test -f "$app/zephyr.signed.confirmed.hex" \
    || { echo "FAIL: no confirmed hex, is CONFIG_MCUBOOT_GENERATE_CONFIRMED_IMAGE still y?"; exit 1; }
  ! cmp -s "$app/zephyr.signed.hex" "$app/zephyr.signed.confirmed.hex" \
    || { echo "FAIL: the confirmed hex is byte-identical to the unconfirmed one"; exit 1; }
}

stage_artifacts() {
  local version=$1 installer
  if is_esp32; then
    installer=$slug.factory.bin
    "$python" "$tree/scripts/factory_image.py" "$build/$installer" \
      "$build/mcuboot/zephyr/zephyr.bin" "$app/zephyr.dts" "$app/zephyr.signed.confirmed.bin"
  else
    installer=$slug.uf2
    "$python" "$tree/scripts/mkuf2.py" "$board" "$build/$installer" \
      "$build/mcuboot/zephyr/zephyr.hex" "$app/zephyr.signed.confirmed.hex"
  fi
  rm -rf "$out" && mkdir -p "$out"
  cp "$build/$installer" "$out/$installer"
  if has_hub; then
    cp "$app/zephyr.signed.bin" "$out/$slug.full.signed.bin"
  else
    cp "$app/zephyr.signed.bin" "$out/$slug.signed.bin"
  fi
  cp "$app/zephyr.signed.confirmed.bin" "$out/$slug.signed.confirmed.bin"
  echo "$slug $version $(git -C "$tree" rev-parse --short HEAD) $channel" > "$out/$slug.version"
}

main
