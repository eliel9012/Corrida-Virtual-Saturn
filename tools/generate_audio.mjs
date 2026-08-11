import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '..');
const audioDir = path.join(root, 'saturn', 'audio-tracks');
const audioPath = path.join(audioDir, '02-race.raw');
const sampleRate = 44100;
const silenceSeconds = 2;
const musicSeconds = 12;
const totalSeconds = silenceSeconds + musicSeconds;
const frames = sampleRate * totalSeconds;
const pcm = Buffer.alloc(frames * 4);
const bassNotes = [55, 55, 65.41, 73.42, 55, 82.41, 73.42, 65.41];
const leadNotes = [220, 261.63, 293.66, 329.63, 293.66, 261.63, 246.94, 196];

for (let frame = sampleRate * silenceSeconds; frame < frames; frame += 1) {
  const local = frame - sampleRate * silenceSeconds;
  const t = local / sampleRate;
  const step = Math.floor(t * 4) % bassNotes.length;
  const beatPhase = (t * 4) % 1;
  const bassPhase = (t * bassNotes[step]) % 1;
  const leadPhase = (t * leadNotes[step]) % 1;
  const kick = Math.sin(2 * Math.PI * (70 - beatPhase * 40) * beatPhase) * Math.exp(-beatPhase * 8);
  const bass = (bassPhase < 0.5 ? 1 : -1) * 0.24;
  const lead = (2 * Math.abs(2 * leadPhase - 1) - 1) * 0.16;
  const noise = (((local * 1103515245 + 12345) >>> 16) & 255) / 255 - 0.5;
  const hat = beatPhase > 0.48 && beatPhase < 0.62 ? noise * 0.10 : 0;
  const fade = Math.min(1, t * 3, (musicSeconds - t) * 3);
  const mono = Math.max(-1, Math.min(1, (bass + lead + kick * 0.35 + hat) * fade));
  const left = Math.round(mono * 18000);
  const right = Math.round((mono * 0.92 + lead * 0.08) * 18000);
  pcm.writeInt16LE(left, frame * 4);
  pcm.writeInt16LE(right, frame * 4 + 2);
}

fs.mkdirSync(audioDir, { recursive: true });
fs.writeFileSync(audioPath, pcm);
console.log(`Generated ${path.relative(root, audioPath)}: ${totalSeconds}s CDDA.`);

