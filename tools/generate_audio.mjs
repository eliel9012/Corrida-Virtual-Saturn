// The race music, written and synthesised here: 32 bars in A minor, about a minute, made to loop.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '..');
const audioDir = path.join(root, 'saturn', 'audio-tracks');
const audioPath = path.join(audioDir, '02-race.raw');

const RATE = 44100;
const SECTOR = 588;                     // sample frames in a CD sector
const BEAT = SECTOR * 34;               // 132 beats a minute, a whole number of sectors: the loop is exact
const STEP = BEAT / 4;                  // sixteenth note
const BARS = 32;
const pregap = SECTOR * 150;
const length = BEAT * 4 * BARS;

const left = new Float32Array(length);
const right = new Float32Array(length);
const echo = new Float32Array(length);  // what goes to the delay

const hz = (note) => 440 * 2 ** ((note - 69) / 12);
let seed = 1;
const noise = () => {
  seed = (Math.imul(seed, 1103515245) + 12345) >>> 0;
  return (seed >>> 15) / 65536 - 1;
};

// every note wraps round the end, so tails cross the loop point
const add = (at, frames, pan, send, sample) => {
  const l = Math.cos((pan + 1) * Math.PI / 4), r = Math.sin((pan + 1) * Math.PI / 4);
  for (let i = 0; i < frames; i += 1) {
    const v = sample(i, i / RATE);
    const k = (Math.floor(at) + i) % length;
    left[k] += v * l;
    right[k] += v * r;
    echo[k] += v * send;
  }
};

const saw = (note, at, steps, { gain, pan = 0, send = 0, cutoff = 4000, decay = 3, detune = 0.006, attack = 0.004, vibrato = 0 }) => {
  const f = hz(note), hold = steps * STEP / RATE;
  let a = 0, b = 0.37, low = 0, band = 0;
  add(at, Math.floor((hold + 0.06) * RATE), pan, send, (_, t) => {
    const bend = 1 + vibrato * Math.min(1, t * 3) * Math.sin(t * 34);
    a = (a + f * (1 + detune) * bend / RATE) % 1;
    b = (b + f * (1 - detune) * bend / RATE) % 1;
    const c = Math.min(0.9, 2 * Math.sin(Math.PI * (400 + cutoff * Math.exp(-t * decay)) / RATE));
    low += c * band;                    // resonant low-pass filter
    band += c * ((a + b - 1) - low - 0.7 * band);
    return low * gain * Math.min(1, t / attack) * Math.min(1, Math.max(0, (hold + 0.06 - t) / 0.06));
  });
};

const kick = (at) => add(at, RATE * 0.28, 0, 0, (_, t) => Math.sin(2 * Math.PI * (46 * t + 5.2 * (1 - Math.exp(-t * 34)))) * Math.exp(-t * 11) * 0.62);
const snare = (at, g = 1) => add(at, RATE * 0.22, 0.05, 0.12, (_, t) => (noise() * Math.exp(-t * 19) * 0.3 + Math.sin(2 * Math.PI * 190 * t) * Math.exp(-t * 28) * 0.26) * g);
const hat = (at, open) => {
  let last = 0;
  add(at, RATE * (open ? 0.16 : 0.05), 0.3, 0, (_, t) => {
    const n = noise(), v = n - last;
    last = n;
    return v * Math.exp(-t * (open ? 18 : 70)) * 0.085;
  });
};

// root, chord notes
const CHORDS = {
  Am: [45, [57, 60, 64]], F: [41, [57, 60, 65]], C: [48, [55, 60, 64]], G: [43, [55, 59, 62]],
  Dm: [50, [57, 62, 65]], Em: [40, [55, 59, 64]], E: [40, [56, 59, 64]],
};
const PROGRESSION = [
  'Am', 'Am', 'F', 'G', 'Am', 'Am', 'F', 'E',
  'Am', 'F', 'C', 'G', 'Am', 'F', 'Dm', 'E',
  'F', 'G', 'Am', 'C', 'F', 'G', 'Am', 'Am',
  'Dm', 'Am', 'F', 'C', 'Dm', 'Am', 'E', 'E',
];
// lead: [bar, sixteenth, note, sixteenths]
const VERSE = [
  [8, 0, 76, 6], [8, 6, 74, 2], [8, 8, 72, 4], [8, 12, 74, 4], [9, 0, 72, 6], [9, 6, 69, 10],
  [10, 0, 67, 4], [10, 4, 72, 4], [10, 8, 76, 6], [10, 14, 77, 2], [11, 0, 74, 12],
  [12, 0, 76, 6], [12, 6, 79, 2], [12, 8, 81, 8], [13, 0, 79, 4], [13, 4, 77, 4], [13, 8, 76, 4], [13, 12, 72, 4],
  [14, 0, 74, 6], [14, 6, 76, 2], [14, 8, 77, 8], [15, 0, 76, 8], [15, 8, 80, 8],
];
const CHORUS = [
  [16, 0, 81, 6], [16, 6, 79, 6], [16, 12, 77, 4], [17, 0, 79, 6], [17, 6, 77, 6], [17, 12, 74, 4],
  [18, 0, 76, 6], [18, 6, 72, 6], [18, 12, 76, 4], [19, 0, 79, 12], [19, 12, 76, 4],
  [20, 0, 81, 6], [20, 6, 79, 6], [20, 12, 77, 4], [21, 0, 79, 6], [21, 6, 83, 6], [21, 12, 86, 4],
  [22, 0, 84, 8], [22, 8, 81, 8], [23, 0, 81, 14],
];

for (let bar = 0; bar < BARS; bar += 1) {
  const at = bar * 16 * STEP, [low, chord] = CHORDS[PROGRESSION[bar]];
  const quiet = bar >= 24 && bar < 28, full = bar >= 8 && !quiet;

  for (let s = 0; s < 16; s += 1) {
    const t = at + s * STEP;
    if (s % 4 === 0 && !quiet) kick(t);
    if (s % 8 === 4 && (bar >= 2 || s === 12)) snare(t);
    if (s % 2 === 0) hat(t, s % 4 === 2 && !quiet);
    else if (full) hat(t, false);
    if (bar % 8 === 7 && s >= 12) snare(t, 0.4 + (s - 12) * 0.15);
    if (s % 2 === 0) saw(low - 12 + (s % 4 === 2 ? 12 : 0), t, 1.7, { gain: 0.3, cutoff: 1500, decay: 12 });
    if (bar >= 4 && !(bar >= 16 && bar < 24)) {
      const n = chord[[0, 1, 2, 1][s % 4]] + (s % 8 >= 4 ? 12 : 0);
      saw(n, t, 0.9, { gain: 0.085, pan: s % 2 ? 0.6 : -0.6, send: 0.3, cutoff: quiet ? 1200 + (bar - 24) * 900 : 3000, decay: 14 });
    }
  }
  chord.forEach((n, i) => saw(n, at, 15.6, { gain: 0.06, pan: (i - 1) * 0.7, cutoff: 1300, decay: 0.4, detune: 0.009, attack: 0.05 }));
}
for (const [bar, s, note, steps] of [...VERSE, ...CHORUS]) {
  saw(note, (bar * 16 + s) * STEP, steps * 0.95, { gain: 0.17, pan: -0.05, send: 0.35, cutoff: 4200, decay: 2, vibrato: 0.004 });
}

// delay of three sixteenths, bouncing between the sides; run twice so the end feeds the start
const gap = STEP * 3, ring = [new Float32Array(gap), new Float32Array(gap)];
for (let i = 0; i < length * 2; i += 1) {
  const k = i % length, d = i % gap, l = ring[0][d], r = ring[1][d];
  ring[0][d] = echo[k] + r * 0.42;
  ring[1][d] = l * 0.8;
  if (i >= length) {
    left[k] += l * 0.5;
    right[k] += r * 0.5;
  }
}

const pcm = Buffer.alloc((pregap + length) * 4);
for (let i = 0; i < length; i += 1) {
  pcm.writeInt16LE(Math.round(Math.tanh(left[i] * 1.15) * 23000), (pregap + i) * 4);
  pcm.writeInt16LE(Math.round(Math.tanh(right[i] * 1.15) * 23000), (pregap + i) * 4 + 2);
}
fs.mkdirSync(audioDir, { recursive: true });
fs.writeFileSync(audioPath, pcm);
console.log(`Generated ${path.relative(root, audioPath)}: ${((pregap + length) / RATE).toFixed(1)}s CDDA.`);
