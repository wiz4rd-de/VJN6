// Web MIDI test double (SPEC §10): replaces navigator.requestMIDIAccess before the page's scripts run
// (page.addInitScript). It records every request, injects messages on its input, and can reject the request or grant it without SysEx (AC-SC2).
//
// The function below is serialised into the page, so it must not reference anything outside itself.

export type MidiMode = 'grant' | 'reject' | 'nosysex';

export const MIDI_IN_ID = 'vjn6-test-in';

export interface MidiDoubleApi {
  /** The options of every requestMIDIAccess call. */
  requests(): unknown[];
  /** Delivers one MIDI message on the input, as a midimessage event. */
  inject(bytes: number[]): void;
  /** True once the page listens to the input. */
  listening(): boolean;
}

export function installMidiDouble(cfg: { mode: MidiMode; inId: string }): void {
  const requests: unknown[] = [];

  class FakePort extends EventTarget {
    readonly manufacturer = 'VJN6 tests';
    readonly version = '1';
    state = 'connected';
    connection = 'closed';
    onstatechange: ((e: Event) => void) | null = null;
    constructor(
      readonly id: string,
      readonly name: string,
      readonly type: 'input',
    ) {
      super();
    }
    open(): Promise<this> {
      this.connection = 'open';
      return Promise.resolve(this);
    }
    close(): Promise<this> {
      this.connection = 'closed';
      return Promise.resolve(this);
    }
  }

  class FakeInput extends FakePort {
    onmidimessage: ((e: Event) => void) | null = null;
    constructor(id: string, name: string) {
      super(id, name, 'input');
    }
    receive(bytes: number[]): void {
      const e = new Event('midimessage');
      Object.defineProperty(e, 'data', { value: new Uint8Array(bytes) });
      this.dispatchEvent(e);
      if (typeof this.onmidimessage === 'function') this.onmidimessage(e);
    }
  }

  const input = new FakeInput(cfg.inId, 'VJN6 Test Keys');
  const access = Object.assign(new EventTarget(), {
    inputs: new Map([[input.id, input]]),
    outputs: new Map(),
    sysexEnabled: cfg.mode !== 'nosysex',
    onstatechange: null as ((e: Event) => void) | null,
  });

  function requestMIDIAccess(options?: unknown): Promise<typeof access> {
    requests.push(options ?? null);
    if (cfg.mode === 'reject') {
      return Promise.reject(new DOMException('Web MIDI denied by the test double', 'SecurityError'));
    }
    return Promise.resolve(access);
  }

  Object.defineProperty(Navigator.prototype, 'requestMIDIAccess', {
    value: requestMIDIAccess,
    configurable: true,
    writable: true,
  });

  const api: MidiDoubleApi = {
    requests: () => requests.slice(),
    inject: (bytes) => input.receive(bytes),
    listening: () => typeof input.onmidimessage === 'function',
  };
  (window as unknown as { __midiDouble: MidiDoubleApi }).__midiDouble = api;
}
