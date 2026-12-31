'use strict';
// Run with: node --test viewer/tests/*.test.js
const test = require('node:test'), assert = require('node:assert');
const PlayStation = require('../playstation.js');

const SECTOR = 2352;
const word = value => [value & 255, value >> 8 & 255];
const long = value => [...word(value), ...word(value >>> 16)];

/** A file like those of the browser. */
const fileOf = bytes => ({ slice: (from, to) => ({ arrayBuffer: async () => bytes.slice(from, to).buffer }) });

function entry(name, sector, size, directory = false) {
  const bytes = new Uint8Array(34 + name.length + (name.length & 1 ? 0 : 1));
  bytes[0] = bytes.length;
  bytes.set(long(sector), 2);
  bytes.set(long(size), 10);
  bytes[25] = directory ? 2 : 0;
  bytes[32] = name.length;
  bytes.set(Buffer.from(name, 'latin1'), 33);
  return [...bytes];
}

/** A picture of one colour: 6 blocks per square, each with a first value and nothing else. */
function flatPicture(squares, [red, blue, light]) {
  const bits = Array.from({ length: squares }, () => [red, blue, light, light, light, light].map(value => (value & 1023).toString(2).padStart(10, '0') + '10').join('')).join('').padEnd(squares * 72 + 32, '0');
  const bytes = [...word(0), ...word(0x3800), ...word(1), ...word(2)];
  for (let i = 0; i + 16 <= bits.length; i += 16) bytes.push(...word(parseInt(bits.slice(i, i + 16), 2)));
  return Uint8Array.from(bytes);
}

test('finds the files of a disc, in its folders', async () => {
  const bytes = new Uint8Array(24 * SECTOR), put = (sector, content) => bytes.set(content, sector * SECTOR + 24);
  put(16, [1, ...Buffer.from('CD001')]);
  put(16, []); bytes.set(long(20), 16 * SECTOR + 24 + 158); bytes.set(long(2048), 16 * SECTOR + 24 + 166);
  put(20, [...entry('\0', 20, 2048, true), ...entry('\x01', 20, 2048, true), ...entry('DATA', 21, 2048, true)]);
  put(21, entry('HELLO.TXT;1', 22, 5));
  put(22, Buffer.from('dino!'));
  const disc = await PlayStation.Disc.open(fileOf(bytes));
  assert.deepEqual([...disc.files.keys()], ['HELLO.TXT']);
  assert.equal(Buffer.from(await disc.read('HELLO.TXT')).toString(), 'dino!');
});

test('refuses a file that is not a disc', async () => {
  await assert.rejects(PlayStation.Disc.open(fileOf(new Uint8Array(24 * SECTOR))));
});

test('decodes a grey picture', () => {
  const { width, height, pixels } = PlayStation.decodePicture(flatPicture(6, [0, 0, 100]), 48, 32);
  assert.deepEqual([width, height, pixels.length], [48, 32, 1536]);
  // 100 × 2 / 8 above the middle grey.
  for (const pixel of pixels) assert.equal(pixel, 0xff999999);
});

test('puts red in the red', () => {
  const [pixel] = PlayStation.decodePicture(flatPicture(1, [200, 0, 0]), 16, 16).pixels;
  assert.ok((pixel & 255) > (pixel >> 8 & 255) && (pixel >> 16 & 255) === 128);
});

test('decodes the silence and the shift of a sound', () => {
  const sector = new Uint8Array(SECTOR);
  sector[19] = 4; // one ear, 18,900 values per second
  sector[24 + 4] = 8; // first unit: shift of 8, no filter
  sector[24 + 16] = 0x01;
  const { rate, ears } = PlayStation.decodeSound([sector]);
  assert.equal(rate, 18900);
  assert.equal(ears.length, 1);
  assert.equal(ears[0].length, 18 * 8 * 28);
  assert.equal(ears[0][0], 16 / 32768);
  assert.ok(ears[0].slice(1).every(value => value === 0));
});
