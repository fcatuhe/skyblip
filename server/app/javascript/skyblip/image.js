import { hex } from '#skyblip/link';

const MCUBOOT_MAGIC = 0x96f3b83d;
const HEADER_BYTES = 32;
const HEADER_SIZE_OFFSET = 8;
const IMAGE_SIZE_OFFSET = 12;
const VERSION_OFFSET = 20;
const TLV_MAGIC = 0x6907;
const PROTECTED_TLV_MAGIC = 0x6908;
const TLV_INFO_BYTES = 4;
const TLV_KEYHASH = 0x01;
const TLV_IMU_PIN = 0x00a0;
const TLV_IMU_FULL = 0x00a1;
const TLV_USB_LINK = 0x00a2;
const TLV_IMAGE_CLASS = 0x0075;
const CLASS_BYTES = 16;
const PRODUCT_CLASSES = {
  d1d4d6655f2b5695ad59f122902c2120: 'go',
  '46d97790da405396a354779456a09465': 'bravo',
  '0545ac4c7bfa5292a1b3e0690ec49dda': 'skypost',
};
const KEY_HASH_BYTES = 32;
const KEY_PREFIX_BYTES = 4;
const PIN_BYTES = 32;
const DIGEST_PREFIX = /^[0-9a-f]{16}$/;

export function readImage(bytes) {
  if (bytes.length < HEADER_BYTES) return null;
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  if (view.getUint32(0, true) !== MCUBOOT_MAGIC) return null;
  return {
    version: {
      major: view.getUint8(VERSION_OFFSET),
      minor: view.getUint8(VERSION_OFFSET + 1),
      revision: view.getUint16(VERSION_OFFSET + 2, true),
      build: view.getUint32(VERSION_OFFSET + 4, true),
    },
    key: signingKey(view),
    bytes: bytes.length,
    ...protectedOf(view),
  };
}

function unread() {
  return { imu: { pin: null, full: null }, product: null, usbLink: false };
}

function protectedOf(view) {
  const start = view.getUint16(HEADER_SIZE_OFFSET, true) + view.getUint32(IMAGE_SIZE_OFFSET, true);
  if (start + TLV_INFO_BYTES > view.byteLength || view.getUint16(start, true) !== PROTECTED_TLV_MAGIC) return unread();
  const end = start + view.getUint16(start + 2, true);
  if (end > view.byteLength) return unread();
  const found = unread();
  for (let at = start + TLV_INFO_BYTES; at + TLV_INFO_BYTES <= end;) {
    const type = view.getUint16(at, true);
    const length = view.getUint16(at + 2, true);
    const value = at + TLV_INFO_BYTES;
    if (value + length > end) return unread();
    const bytes = () => new Uint8Array(view.buffer, view.byteOffset + value, length);
    if (type === TLV_IMU_PIN && length === PIN_BYTES) found.imu.pin = hex(bytes());
    if (type === TLV_IMU_FULL && length === 1) found.imu.full = view.getUint8(value) === 1;
    if (type === TLV_USB_LINK && length === 1) found.usbLink = view.getUint8(value) === 1;
    if (type === TLV_IMAGE_CLASS && length === CLASS_BYTES) found.product = PRODUCT_CLASSES[hex(bytes())] ?? 'unknown';
    at = value + length;
  }
  return found;
}

export function imageEnd(bytes) {
  if (bytes.length < HEADER_BYTES) return null;
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  if (view.getUint32(0, true) !== MCUBOOT_MAGIC) return null;
  let at = view.getUint16(HEADER_SIZE_OFFSET, true) + view.getUint32(IMAGE_SIZE_OFFSET, true);
  if (at + TLV_INFO_BYTES <= view.byteLength && view.getUint16(at, true) === PROTECTED_TLV_MAGIC) at += view.getUint16(at + 2, true);
  if (at + TLV_INFO_BYTES > view.byteLength || view.getUint16(at, true) !== TLV_MAGIC) return null;
  const end = at + view.getUint16(at + 2, true);
  return end <= view.byteLength ? end : null;
}

export function imageProductRefusal(imageProduct, deviceProduct) {
  if (imageProduct && deviceProduct && imageProduct !== deviceProduct) return 'wrong_product';
  if (!imageProduct && deviceProduct) return 'unmarked_image';
  return null;
}

export function fullImageNeeded(deviceImu, pin) {
  if (deviceImu === 'none') return false;
  const verified = DIGEST_PREFIX.test(deviceImu ?? '');
  return !(verified && pin?.startsWith(deviceImu));
}

function signingKey(view) {
  let at = view.getUint16(HEADER_SIZE_OFFSET, true) + view.getUint32(IMAGE_SIZE_OFFSET, true);
  if (at + TLV_INFO_BYTES <= view.byteLength && view.getUint16(at, true) === PROTECTED_TLV_MAGIC) at += view.getUint16(at + 2, true);
  if (at + TLV_INFO_BYTES > view.byteLength || view.getUint16(at, true) !== TLV_MAGIC) return null;
  const end = Math.min(at + view.getUint16(at + 2, true), view.byteLength);
  for (at += TLV_INFO_BYTES; at + TLV_INFO_BYTES <= end; ) {
    const type = view.getUint16(at, true);
    const length = view.getUint16(at + 2, true);
    at += TLV_INFO_BYTES;
    if (type === TLV_KEYHASH && length === KEY_HASH_BYTES && at + length <= end) return hex(new Uint8Array(view.buffer, view.byteOffset + at, KEY_PREFIX_BYTES)).toUpperCase();
    at += length;
  }
  return null;
}

export function versionText({ major, minor, revision, build }) {
  return `${major}.${minor}.${revision}+${build}`;
}

export function versionName(text, release) {
  const version = release ? parseVersion(text) : null;
  return version ? `v${version.major}.${version.minor}.${version.revision}` : text;
}

export function parseVersion(text) {
  const match = /^(\d+)\.(\d+)\.(\d+)(?:[.+](\d+))?$/.exec(text || '');
  if (!match) return null;
  const [major, minor, revision] = match.slice(1, 4).map(Number);
  return { major, minor, revision, build: match[4] === undefined ? 0 : Number(match[4]) };
}

export function compareVersions(a, b) {
  for (const part of ['major', 'minor', 'revision', 'build']) {
    if (a[part] !== b[part]) return a[part] < b[part] ? -1 : 1;
  }
  return 0;
}

export const USB_LINK_RELEASE = { major: 0, minor: 8, revision: 6, build: 0 };

export function releaseHasUsbLink(text) {
  const version = parseVersion(text);
  if (!version) return false;
  return compareVersions({ ...version, build: 0 }, USB_LINK_RELEASE) >= 0;
}

export async function sha256(bytes) {
  return new Uint8Array(await crypto.subtle.digest('SHA-256', bytes));
}
