// Front-panel layout (§5.2): the section boxes and every control with its position in the
// 1400 × 560 logical canvas. The order of CONTROLS is the Tab order (R-U3): sections left to right,
// then the memory row, then the right edge.

import { Field, HPF_BASS_BOOST, Led, Perf, type ButtonName } from '../protocol';

export const CANVAS_W = 1400;
export const CANVAS_H = 560;
export const OVERLAY_W = 960;
export const OVERLAY_H = 520;

export const SLIDER_W = 20;
export const SLIDER_H = 300;
export const SLIDER_TOP = 126; // track top for every section slider
export const SLIDER_CAP_H = 14;
export const KNOB = 44;
export const BUTTON = 26;
export const SWITCH_W = 12;
export const SWITCH_STEP = 16; // height per position of a slide switch
export const HEADER_H = 22;

export type CapColor = 'orange' | 'yellow' | 'grey' | 'white';
export type SectionId = 'controller' | 'lfo' | 'dco' | 'hpf' | 'vcf' | 'vca' | 'env' | 'chorus' | 'memory' | 'right';

export interface BoxDef {
  id: SectionId;
  title: string | null;
  x: number;
  y: number;
  w: number;
  h: number;
}

/** §5.2 boxes, exactly. */
export const BOXES: readonly BoxDef[] = [
  { id: 'controller', title: 'CONTROLLER', x: 20, y: 60, w: 180, h: 400 },
  { id: 'lfo', title: 'LFO', x: 216, y: 60, w: 100, h: 400 },
  { id: 'dco', title: 'DCO', x: 332, y: 60, w: 300, h: 400 },
  { id: 'hpf', title: 'HPF', x: 648, y: 60, w: 60, h: 400 },
  { id: 'vcf', title: 'VCF', x: 724, y: 60, w: 230, h: 400 },
  { id: 'vca', title: 'VCA', x: 970, y: 60, w: 90, h: 400 },
  { id: 'env', title: 'ENV', x: 1076, y: 60, w: 160, h: 400 },
  { id: 'chorus', title: 'CHORUS', x: 1252, y: 60, w: 60, h: 400 },
  { id: 'memory', title: null, x: 20, y: 476, w: 1292, h: 76 },
  { id: 'right', title: null, x: 1328, y: 60, w: 52, h: 492 },
];

export interface SwitchPos {
  value: number;
  label: string;
}

interface Common {
  /** Stable key, also the data-testid suffix (`ctl-<id>`). */
  id: string;
  /** ARIA name and tooltip legend (R-P5, R-U3). */
  aria: string;
}

export interface SliderDef extends Common {
  kind: 'slider';
  field: number;
  /** Panel legend above the track ("\n" breaks lines). */
  label: string;
  x: number; // track left
  y: number; // track top
}

export interface KnobDef extends Common {
  kind: 'knob';
  perf: number;
  label: string;
  x: number; // top-left of the 44 × 44 knob
  y: number;
}

export interface SwitchDef extends Common {
  kind: 'switch';
  target: { field: number } | { perf: number };
  /** Positions from top to bottom. */
  positions: readonly SwitchPos[];
  /** Position labels beside the body ('side') or above and below it ('ends', two positions). */
  labels: 'side' | 'ends';
  legend?: string;
  legendAt?: 'above' | 'below';
  x: number; // body left
  y: number; // body top
}

export interface ButtonDef extends Common {
  kind: 'button';
  b: ButtonName;
  i?: number;
  /** `ButtonLed` index; CHORUS OFF has no LED (§5.2). */
  led?: number;
  cap: CapColor;
  label: string;
  x: number; // cap left
  y: number; // cap top
  momentary?: boolean;
  /** Tooltip naming the combination press (R-U4). */
  combo?: string;
}

export interface LeverDef extends Common {
  kind: 'lever';
  label: string;
  x: number;
  y: number;
  w: number;
  h: number;
}

export interface LedDef {
  kind: 'led';
  id: 'led';
  x: number;
  y: number;
}

export type ControlDef = SliderDef | KnobDef | SwitchDef | ButtonDef | LeverDef | LedDef;

export interface TextDef {
  id: string;
  text: string;
  x: number;
  y: number;
  align: 'left' | 'center';
  kind?: 'group' | 'wordmark' | 'badge';
}

const slider = (id: string, aria: string, field: number, label: string, x: number): SliderDef => ({
  kind: 'slider',
  id,
  aria,
  field,
  label,
  x,
  y: SLIDER_TOP,
});

const knob = (id: string, aria: string, perf: number, label: string, x: number, y: number): KnobDef => ({
  kind: 'knob',
  id,
  aria,
  perf,
  label,
  x,
  y,
});

const MEM_CAP_Y = 494;
const bankX = (i: number) => 206 + (i - 1) * 34;
const patchX = (i: number) => 502 + (i - 1) * 34;

function bankCombo(i: number): string | undefined {
  if (i === 1) return 'Shift+click with BANK 5 lit: bank 6';
  if (i === 2) return 'Shift+click with BANK 5 lit: bank 7';
  if (i === 5) return 'Shift+click with BANK 1 lit: bank 6, with BANK 2 lit: bank 7';
  return undefined;
}

export const CONTROLS: readonly ControlDef[] = [
  // ---- Controller ----
  knob('volume', 'VOLUME', Perf.VOLUME, 'VOLUME', 32, 94),
  {
    kind: 'switch',
    id: 'oct-transpose',
    aria: 'OCTAVE TRANSPOSE',
    target: { perf: Perf.OCT_TRANSPOSE },
    positions: [
      { value: 2, label: 'U' },
      { value: 1, label: 'N' },
      { value: 0, label: 'D' },
    ],
    labels: 'side',
    legend: 'OCTAVE\nTRANSPOSE',
    legendAt: 'below',
    x: 106,
    y: 92,
  },
  {
    kind: 'button',
    id: 'lfo-trig',
    aria: 'LFO TRIG',
    b: 'lfoTrig',
    led: Led.LFO_TRIG,
    cap: 'white',
    label: 'LFO TRIG',
    x: 154,
    y: 106,
    momentary: true,
  },
  knob('bend-dco', 'BENDER DCO', Perf.BEND_DCO, 'DCO', 48, 196),
  knob('bend-vcf', 'BENDER VCF', Perf.BEND_VCF, 'VCF', 128, 196),
  {
    // beside its TIME knob, because the memory row is full
    kind: 'button',
    id: 'portamento',
    aria: 'PORTAMENTO',
    b: 'portamento',
    led: Led.PORTA,
    cap: 'white',
    label: 'PORTA ON',
    x: 57,
    y: 284,
  },
  knob('porta-time', 'PORTAMENTO TIME', Perf.PORTA_TIME, 'PORTAMENTO', 128, 272),
  { kind: 'lever', id: 'lever', aria: 'BENDER', label: 'BENDER', x: 26, y: 356, w: 148, h: 60 },

  // ---- LFO ----
  slider('lfo-rate', 'LFO RATE', Field.LFO_RATE, 'RATE', 234),
  slider('lfo-delay', 'LFO DELAY TIME', Field.LFO_DELAY, 'DELAY\nTIME', 270),
  {
    kind: 'switch',
    id: 'lfo-mode',
    aria: 'LFO TRIG MODE',
    target: { perf: Perf.LFO_TRIG_MODE },
    positions: [
      { value: 0, label: 'AUTO' },
      { value: 1, label: 'MAN' },
    ],
    labels: 'ends',
    legend: 'MODE',
    legendAt: 'above',
    x: 300,
    y: 236,
  },

  // ---- DCO ----
  slider('dco-lfo', 'DCO LFO', Field.DCO_LFO, 'LFO', 350),
  slider('dco-pwm', 'DCO PWM', Field.DCO_PWM, 'PWM', 386),
  {
    kind: 'switch',
    id: 'pwm-mode',
    aria: 'PWM MODE',
    target: { field: Field.PWM_SRC },
    positions: [
      { value: 0, label: 'LFO' },
      { value: 1, label: 'MAN' },
      { value: 2, label: 'ENV' },
    ],
    labels: 'side',
    legend: 'PWM\nMODE',
    legendAt: 'above',
    x: 418,
    y: 200,
  },
  {
    kind: 'button',
    id: 'pulse',
    aria: 'PULSE',
    b: 'pulse',
    led: Led.PULSE,
    cap: 'yellow',
    label: 'PULSE',
    x: 512,
    y: 144,
  },
  {
    kind: 'button',
    id: 'saw',
    aria: 'SAW',
    b: 'saw',
    led: Led.SAW,
    cap: 'yellow',
    label: 'SAW',
    x: 512,
    y: 200,
  },
  { kind: 'button', id: 'sub', aria: 'SUB', b: 'sub', led: Led.SUB, cap: 'yellow', label: 'SUB', x: 512, y: 256 },
  slider('sub-level', 'SUB LEVEL', Field.SUB_LEVEL, 'SUB\nLEVEL', 562),
  slider('noise', 'NOISE', Field.NOISE, 'NOISE', 598),

  // ---- HPF ----
  {
    kind: 'switch',
    id: 'hpf',
    aria: 'HPF',
    target: { field: Field.HPF },
    positions: [
      { value: 3, label: '3' },
      { value: 2, label: '2' },
      { value: 1, label: '1' },
      { value: 0, label: '0' },
      { value: HPF_BASS_BOOST, label: 'BASS' }, // the bass boost, below flat
    ],
    labels: 'side',
    x: 660,
    y: 236,
  },

  // ---- VCF ----
  slider('vcf-freq', 'VCF FREQ', Field.VCF_FREQ, 'FREQ', 742),
  slider('vcf-res', 'VCF RES', Field.VCF_RES, 'RES', 778),
  {
    kind: 'switch',
    id: 'vcf-pol',
    aria: 'VCF POLARITY',
    target: { field: Field.VCF_POL },
    positions: [
      { value: 0, label: '+' },
      { value: 1, label: '−' },
    ],
    labels: 'ends',
    legend: 'POLARITY',
    legendAt: 'above',
    x: 815,
    y: 236,
  },
  slider('vcf-env', 'VCF ENV', Field.VCF_ENV, 'ENV', 856),
  slider('vcf-lfo', 'VCF LFO', Field.VCF_LFO, 'LFO', 892),
  slider('vcf-kybd', 'VCF KYBD', Field.VCF_KYBD, 'KYBD', 928),

  // ---- VCA ----
  {
    kind: 'switch',
    id: 'vca-mode',
    aria: 'VCA MODE',
    target: { field: Field.VCA_MODE },
    positions: [
      { value: 0, label: 'ENV' },
      { value: 1, label: 'GATE' },
    ],
    labels: 'ends',
    legend: 'MODE',
    legendAt: 'above',
    x: 988,
    y: 236,
  },
  slider('vca-level', 'VCA LEVEL', Field.VCA_LEVEL, 'LEVEL', 1032),

  // ---- ENV ----
  slider('env-a', 'ENV A', Field.ENV_A, 'A', 1096),
  slider('env-d', 'ENV D', Field.ENV_D, 'D', 1132),
  slider('env-s', 'ENV S', Field.ENV_S, 'S', 1168),
  slider('env-r', 'ENV R', Field.ENV_R, 'R', 1204),

  // ---- Chorus ----
  // OFF, I, II are radio buttons; OFF has no LED, and I+II is the combination press
  // CHORUS I <-> CHORUS II (§5.2, R-U4, C-6)
  {
    kind: 'button',
    id: 'chorus-off',
    aria: 'CHORUS OFF',
    b: 'chorusOff',
    cap: 'white',
    label: 'OFF',
    x: 1269,
    y: 144,
  },
  {
    kind: 'button',
    id: 'chorus-i',
    aria: 'CHORUS I',
    b: 'chorusI',
    led: Led.CHORUS_I,
    cap: 'white',
    label: 'I',
    x: 1269,
    y: 200,
    combo: 'Shift+click with CHORUS II lit: I+II',
  },
  {
    kind: 'button',
    id: 'chorus-ii',
    aria: 'CHORUS II',
    b: 'chorusII',
    led: Led.CHORUS_II,
    cap: 'white',
    label: 'II',
    x: 1269,
    y: 256,
    combo: 'Shift+click with CHORUS I lit: I+II',
  },

  // ---- Memory row ----
  { kind: 'led', id: 'led', x: 34, y: 491 },
  ...[1, 2, 3, 4, 5].map(
    (i): ButtonDef => ({
      kind: 'button',
      id: `bank-${i}`,
      aria: `BANK ${i}`,
      b: 'bank',
      i,
      led: Led.BANK1 + i - 1,
      cap: 'orange',
      label: String(i),
      x: bankX(i),
      y: MEM_CAP_Y,
      combo: bankCombo(i),
    }),
  ),
  ...[1, 2, 3, 4, 5, 6, 7, 8].map(
    (i): ButtonDef => ({
      kind: 'button',
      id: `patch-${i}`,
      aria: `PATCH ${i}`,
      b: 'patch',
      i,
      led: Led.PATCH1 + i - 1,
      cap: 'yellow',
      label: String(i),
      x: patchX(i),
      y: MEM_CAP_Y,
    }),
  ),
  {
    kind: 'button',
    id: 'manual',
    aria: 'MANUAL',
    b: 'manual',
    led: Led.MANUAL,
    cap: 'white',
    label: 'MANUAL',
    x: 798,
    y: MEM_CAP_Y,
  },
  {
    kind: 'button',
    id: 'write',
    aria: 'WRITE',
    b: 'write',
    led: Led.WRITE,
    cap: 'grey',
    label: 'WRITE',
    x: 842,
    y: MEM_CAP_Y,
  },
  { kind: 'button', id: 'hold', aria: 'HOLD', b: 'hold', led: Led.HOLD, cap: 'orange', label: 'HOLD', x: 910, y: MEM_CAP_Y },
  {
    kind: 'button',
    id: 'arp-on',
    aria: 'ARPEGGIO ON',
    b: 'arpOn',
    led: Led.ARP,
    cap: 'grey',
    label: 'ON',
    x: 972,
    y: MEM_CAP_Y,
  },
  {
    kind: 'switch',
    id: 'arp-mode',
    aria: 'ARPEGGIO MODE',
    target: { perf: Perf.ARP_MODE },
    positions: [
      { value: 0, label: 'UP' },
      { value: 1, label: 'U&D' },
      { value: 2, label: 'DOWN' },
    ],
    labels: 'side',
    x: 1040,
    y: 484,
  },
  {
    kind: 'switch',
    id: 'arp-range',
    aria: 'ARPEGGIO RANGE',
    target: { perf: Perf.ARP_RANGE },
    positions: [
      { value: 3, label: '3' },
      { value: 2, label: '2' },
      { value: 1, label: '1' },
    ],
    labels: 'side',
    x: 1112,
    y: 484,
  },
  knob('arp-rate', 'ARPEGGIO RATE', Perf.ARP_RATE, 'RATE', 1168, 478),

  // ---- Right edge ----
  knob('tune', 'TUNE', Perf.TUNE, 'TUNE', 1332, 94),
];

export const TEXTS: readonly TextDef[] = [
  { id: 'bender-sens', text: 'BENDER SENS', x: 110, y: 178, align: 'center', kind: 'group' },
  { id: 'bank', text: 'BANK', x: 206, y: 538, align: 'left', kind: 'group' },
  { id: 'patch', text: 'PATCH', x: 502, y: 538, align: 'left', kind: 'group' },
  { id: 'arpeggio', text: 'ARPEGGIO', x: 972, y: 538, align: 'left', kind: 'group' },
  { id: 'arp-mode', text: 'MODE', x: 1056, y: 538, align: 'center', kind: 'group' },
  { id: 'arp-range', text: 'RANGE', x: 1122, y: 538, align: 'center', kind: 'group' },
  { id: 'wordmark', text: 'VJN6', x: 1354, y: 466, align: 'center', kind: 'wordmark' },
];
