import { connect as connectBle, hasWebBluetooth, tap as tapBle } from '#skyblip/ble';
import { connectUsb, hasWebSerial, isUsbHandle, tapUsb } from '#skyblip/usb_link';

export { isUsbHandle };

export function canConnect(device = null) {
  return isUsbHandle(device) ? hasWebSerial() : hasWebBluetooth();
}

export function connect(options) {
  return isUsbHandle(options?.device) ? connectUsb(options) : connectBle(options);
}

export function tap(device, listener) {
  return isUsbHandle(device) ? tapUsb(device, listener) : tapBle(device, listener);
}
