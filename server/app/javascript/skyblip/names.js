const PRODUCT_NAME = /^skyBlip (Go\+?|Bravo) ([0-9A-F]+)$/;
const STATION_NAME = /^skyPost\b.* ([0-9A-F]{6})$/;
const PENDING_NAME = /^activate ([0-9A-F]+) (skyBlip|skyPost)$/;
const SLUG = /^(go|bravo|post|activate-go|activate-post|activate)-([0-9a-f]+)$/;
const PENDING_KIND = { skyBlip: 'activate-go', skyPost: 'activate-post' };
const PRODUCT_OF_KIND = { go: 'go', bravo: 'bravo', post: 'skypost', 'activate-go': 'go', 'activate-post': 'skypost' };
const KIND_OF_PRODUCT = { go: 'go', bravo: 'bravo', skypost: 'post' };

export const PRODUCTS = Object.freeze(['go', 'bravo', 'skypost']);

function partsOf(slug) {
  const [, kind, code] = String(slug ?? '').match(SLUG) ?? [];
  if (!kind) return null;
  return { kind: kind === 'activate' ? 'activate-go' : kind, code };
}

export function tagText(tag) {
  return tag.toString(16).toUpperCase().padStart(4, '0');
}

export function canonicalSlug(slug) {
  const parts = partsOf(slug);
  return parts ? `${parts.kind}-${parts.code}` : slug;
}

export function isPendingSlug(slug) {
  return partsOf(slug)?.kind.startsWith('activate-') ?? false;
}

export function isDeviceSlug(slug) {
  return partsOf(slug) !== null;
}

export function productOfSlug(slug) {
  return PRODUCT_OF_KIND[partsOf(slug)?.kind] ?? null;
}

export function tagOfSlug(slug) {
  const parts = partsOf(slug);
  return parts && (parts.kind === 'bravo' || parts.kind.startsWith('activate-')) ? Number.parseInt(parts.code, 16) : null;
}

export function assignedSlug(product, address) {
  return `${KIND_OF_PRODUCT[product] ?? 'go'}-${address.toLowerCase()}`;
}

export function pendingSlug(product, tag) {
  return `activate-${KIND_OF_PRODUCT[product]}-${tagText(tag).toLowerCase()}`;
}

export function slugOf(name) {
  if (typeof name !== 'string') return null;
  const product = name.match(PRODUCT_NAME);
  if (product) return `${product[1].startsWith('Go') ? 'go' : 'bravo'}-${product[2].toLowerCase()}`;
  const station = name.match(STATION_NAME);
  if (station) return `post-${station[1].toLowerCase()}`;
  const pending = name.match(PENDING_NAME);
  return pending ? `${PENDING_KIND[pending[2]]}-${pending[1].toLowerCase()}` : null;
}

export function namesOf(slug) {
  const parts = partsOf(slug);
  const code = parts?.code.toUpperCase();
  if (parts?.kind === 'go') return [`skyBlip Go ${code}`, `skyBlip Go+ ${code}`];
  if (parts?.kind === 'bravo') return [`skyBlip Bravo ${code}`];
  if (parts?.kind === 'post') return [`skyPost Deck ${code}`];
  if (parts?.kind === 'activate-go') return [`activate ${code} skyBlip`];
  if (parts?.kind === 'activate-post') return [`activate ${code} skyPost`];
  return [];
}

export function nameOf(slug) {
  return namesOf(slug)[0] ?? slug;
}

export function installedNames(product, tag) {
  const code = tag === undefined || tag === null ? null : tagText(tag);
  if (product === 'go') return code ? { names: [`activate ${code} skyBlip`], namePrefixes: ['skyBlip Go'] } : { namePrefixes: ['activate', 'skyBlip Go'] };
  if (product === 'skypost') return code ? { names: [`activate ${code} skyPost`], namePrefixes: ['skyPost'] } : { namePrefixes: ['activate', 'skyPost'] };
  return code ? { names: [`skyBlip Bravo ${code}`] } : { namePrefixes: ['skyBlip Bravo'] };
}

export function isSkypostName(name) {
  return typeof name === 'string' && (/^skyPost\b/.test(name) || /^activate [0-9A-F]+ skyPost$/.test(name));
}

export function stationSlugOfName(name) {
  const slug = slugOf(name);
  return slug?.startsWith('post-') ? slug : null;
}

export function stationSlugOf(address) {
  return address ? assignedSlug('skypost', address) : null;
}
