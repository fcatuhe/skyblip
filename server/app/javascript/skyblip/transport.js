import { connect as connectBle, hasWebBluetooth, tap as tapBle } from '#skyblip/ble';
import { connectUsb, hasWebSerial, isUsbHandle, tapUsb } from '#skyblip/usb_link';

export { isUsbHandle };

export function canConnect(device = null) {
  if (isUsbHandle(device)) return hasWebSerial();
  if (device) return hasWebBluetooth();
  return hasWebBluetooth() || hasWebSerial();
}

export function connect(options) {
  return isUsbHandle(options?.device) ? connectUsb(options) : connectBle(options);
}

export function tap(device, listener) {
  return isUsbHandle(device) ? tapUsb(device, listener) : tapBle(device, listener);
}
