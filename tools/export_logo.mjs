import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '..');
const source = path.join(root, 'assets', 'corrida-virtual-logo-source.png');
const preview = path.join(root, 'assets', 'corrida-virtual-logo.png');
const rgbPath = path.join(root, 'assets', '.corrida-virtual-logo.rgb');
const texturePath = path.join(root, 'saturn', 'assets', 'LOGO.TEX');
const width = 320;
const height = 224;

function runMagick(args) {
  const result = spawnSync('magick', args, { stdio: 'inherit' });
  if (result.status !== 0) {
    throw new Error(`ImageMagick failed with status ${result.status}`);
  }
}

fs.mkdirSync(path.dirname(texturePath), { recursive: true });
runMagick([
  source,
  '-resize', `${width}x${height}^`,
  '-gravity', 'center',
  '-extent', `${width}x${height}`,
  '-colorspace', 'sRGB',
  '-posterize', '32',
  preview,
]);
runMagick([preview, '-depth', '8', `rgb:${rgbPath}`]);

const rgb = fs.readFileSync(rgbPath);
const texture = Buffer.alloc(width * height * 2);
for (let pixel = 0; pixel < width * height; pixel += 1) {
  const r = rgb[pixel * 3] >> 3;
  const g = rgb[pixel * 3 + 1] >> 3;
  const b = rgb[pixel * 3 + 2] >> 3;
  const packed = 0x8000 | (b << 10) | (g << 5) | r;
  texture.writeUInt16BE(packed, pixel * 2);
}

fs.writeFileSync(texturePath, texture);
fs.rmSync(rgbPath);
console.log(`Generated assets/corrida-virtual-logo.png and saturn/assets/LOGO.TEX (${texture.length} bytes).`);

