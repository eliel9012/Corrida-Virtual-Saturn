import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '..');
const saturnDir = path.join(root, 'saturn');
const cuePath = path.join(saturnDir, 'corrida-virtual-saturn.cue');
const sourceAudio = path.join(saturnDir, 'audio-tracks', '02-race.raw');
const targetAudio = path.join(saturnDir, '02-race.raw');

const cue = fs.readFileSync(cuePath, 'utf8')
  .replaceAll('audio-tracks/02-race.raw', '02-race.raw');
const temporaryCuePath = `${cuePath}.${process.pid}.tmp`;
try {
  fs.writeFileSync(temporaryCuePath, cue);
  fs.renameSync(temporaryCuePath, cuePath);
} finally {
  fs.rmSync(temporaryCuePath, { force: true });
}
fs.copyFileSync(sourceAudio, targetAudio);
console.log('Normalized CUE paths for strict emulators.');
