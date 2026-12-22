// Transportschicht: ein Bytestrom, drei Varianten (BLE, Web Serial, Simulator).

export interface Transport {
  readonly name: string;
  connect(): Promise<void>;
  disconnect(): Promise<void>;
  send(data: Uint8Array): Promise<void>;
  onData: (chunk: Uint8Array) => void;
  onClose: () => void;
}

// UUIDs fest seit 27.11.2026 (SCHNITTSTELLEN 4.1). Der Filter nutzt die Dienst-UUID, nicht den Namen ("theBrutzler Penoid", kann sich ändern).
export const NUS = {
  service: '01640001-432b-4cdc-825c-77bc63fb491c',
  rx: '01640002-432b-4cdc-825c-77bc63fb491c', // App -> Master (Write)
  tx: '01640003-432b-4cdc-825c-77bc63fb491c', // Master -> App (Notify)
};

abstract class Base {
  onData: (c: Uint8Array) => void = () => {};
  onClose: () => void = () => {};
}

export class BleTransport extends Base implements Transport {
  readonly name = 'Bluetooth';
  private dev?: BluetoothDevice;
  private rx?: BluetoothRemoteGATTCharacteristic;
  async connect() {
    // Hauptfilter: Dienst-UUID (Vertrag 4.1). Zusätzlich der Name als Rückfall, falls die UUID in der Werbung fehlt.
    this.dev = await navigator.bluetooth.requestDevice({
      filters: [{ services: [NUS.service] }, { namePrefix: 'theBrutzler' }],
      optionalServices: [NUS.service],
    });
    this.dev.addEventListener('gattserverdisconnected', () => this.onClose());
    const srv = await this.dev.gatt!.connect();
    const svc = await srv.getPrimaryService(NUS.service);
    this.rx = await svc.getCharacteristic(NUS.rx);
    const tx = await svc.getCharacteristic(NUS.tx);
    tx.addEventListener('characteristicvaluechanged', () => {
      const v = tx.value!;
      this.onData(new Uint8Array(v.buffer.slice(v.byteOffset, v.byteOffset + v.byteLength)));
    });
    await tx.startNotifications();
    console.info('BLE verbunden. RX-Eigenschaften:', this.rx.properties, 'TX-Eigenschaften:', tx.properties);
  }
  async disconnect() { this.dev?.gatt?.disconnect(); }
  async send(data: Uint8Array) {
    // BLE-Pakete: konservativ 20 Byte (Standard-MTU 23)
    const noResp = this.rx!.properties.writeWithoutResponse;
    for (let o = 0; o < data.length; o += 20) {
      const part = data.slice(o, o + 20);
      if (noResp) await this.rx!.writeValueWithoutResponse(part); else await this.rx!.writeValue(part);
    }
  }
}

export const BOARD_USB = { usbVendorId: 0x1209, usbProductId: 0x0001 }; // Firmware und USB-Bootloader des Masters (4.7)

export class SerialTransport extends Base implements Transport {
  readonly name = 'USB (Web Serial)';
  private writer?: WritableStreamDefaultWriter<Uint8Array>;
  private reader?: ReadableStreamDefaultReader<Uint8Array>;
  private reading = false;
  /** port: schon freigegebener Port (z. B. nach dem Neustart in den Bootloader), sonst Auswahldialog. */
  constructor(private port?: SerialPort) { super(); }
  /** Bereits freigegebene Ports des Boards (ohne Dialog). */
  static async knownPorts() {
    return (await navigator.serial.getPorts()).filter((p) => {
      const i = p.getInfo(); return i.usbVendorId === BOARD_USB.usbVendorId && i.usbProductId === BOARD_USB.usbProductId;
    });
  }
  async connect() {
    this.port ??= await navigator.serial.requestPort();
    await this.port.open({ baudRate: 115200 }); // CDC: Baudrate ohne Bedeutung
    this.writer = this.port.writable!.getWriter();
    this.reading = true;
    void this.readLoop();
  }
  private async readLoop() {
    const reader = (this.reader = this.port!.readable!.getReader());
    try {
      while (this.reading) {
        const { value, done } = await reader.read();
        if (done) break;
        if (value) this.onData(value);
      }
    } catch { /* Gerät abgezogen */ }
    reader.releaseLock();
    this.onClose();
  }
  async disconnect() {
    this.reading = false;
    await this.reader?.cancel().catch(() => {});
    try { this.writer?.releaseLock(); } catch { /* ignorieren */ }
    await this.port?.close().catch(() => {});
    this.onClose();
  }
  async send(data: Uint8Array) { await this.writer!.write(data); }
}
