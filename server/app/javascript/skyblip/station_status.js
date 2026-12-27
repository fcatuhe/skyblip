import { LINK_REGISTRY } from '#skyblip/link_registry';

const FIELDS = LINK_REGISTRY.frames
  .find(frame => frame.command === 'station_status')
  .keys
  .filter(({ name }) => name !== 'command')
  .map(({ name }) => [name, name.replace(/_(\w)/g, (_, letter) => letter.toUpperCase())]);

export function stationStatusOf(reply) {
  return Object.fromEntries(FIELDS.map(([name, field]) => [field, reply[name] ?? null]));
}
