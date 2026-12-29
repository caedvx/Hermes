// SPDX-License-Identifier: AGPL-3.0-or-later
// Unpacks the figure's frames away from the page. Each point becomes 32 bits: four muscle groups of 5 bits, 4 bits of cover, 8 bits of light.
const WIDE = 324, HIGH = 850, NONE = 31;
const PIECES = [0, 0, 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 8, 8, 9, 9, 10, 10, 10, 10, 12, 12, 12, 13, 13, 14, 14, 14, 14, 15, 15, 16, 16, 17, 17, 17, 17, 17, 17, 18, 18, 18, 18, 19, 19, 19, 19];
const groups = new Uint8Array(256);
groups.set(PIECES);
groups[0] = NONE;

async function pixels(url) {
  const answer = await fetch(url);
  if (!answer.ok) throw new Error(url);
  const image = await createImageBitmap(await answer.blob(), { colorSpaceConversion: 'none' });
  const context = new OffscreenCanvas(image.width, image.height).getContext('2d', { willReadFrequently: true });
  context.drawImage(image, 0, 0);
  image.close();
  return new Uint32Array(context.getImageData(0, 0, context.canvas.width, context.canvas.height).data.buffer);
}

onmessage = async ({ data: { frame, base } }) => {
  try {
    const name = String(frame).padStart(2, '0');
    const [light, parts] = await Promise.all([pixels(`${base}l${name}.webp`), pixels(`${base}p${name}.webp`)]);
    const packed = new Uint32Array(WIDE * HIGH), wide = WIDE * 2;
    for (let y = 0, i = 0; y < HIGH; y++) {
      for (let x = 0; x < WIDE; x++, i++) {
        const cover = parts[(HIGH * 2 + y) * wide + x] & 255;
        if (!cover) continue;
        const at = (y * wide + x) * 2;
        packed[i] = groups[parts[at] & 255] | groups[parts[at + 1] & 255] << 5 | groups[parts[at + wide] & 255] << 10
          | groups[parts[at + wide + 1] & 255] << 15 | Math.round(cover / 17) << 20 | (light[i] & 255) << 24;
      }
    }
    postMessage({ frame, packed }, [packed.buffer]);
  } catch {
    postMessage({ frame });
  }
};
