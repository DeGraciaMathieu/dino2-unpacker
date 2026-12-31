'use strict';
/* The PlayStation disc: its files, its pictures (MDEC), its movies and its sounds. */
const PlayStation = (() => {
  const SECTOR = 2352, HEADER = 24, DATA = 2048;
  const u16 = (bytes, at) => bytes[at] | bytes[at + 1] << 8;
  const u32 = (bytes, at) => (u16(bytes, at) | u16(bytes, at + 2) << 16) >>> 0;
  const ascii = bytes => String.fromCharCode(...bytes);

  /** A track of 2352-byte sectors, read piece by piece: it weighs 480 MB. */
  class Disc {
    static async open(file) {
      const disc = new Disc();
      Object.assign(disc, { file, files: new Map() });
      const volume = await disc.sectors(16, 1);
      if (ascii(volume.subarray(1, 6)) !== 'CD001') throw new Error('ce fichier n’est pas la première piste du disque');
      await disc.explore(u32(volume, 158), u32(volume, 166));
      return disc;
    }

    async raw(sector, count) {
      return new Uint8Array(await this.file.slice(sector * SECTOR, (sector + count) * SECTOR).arrayBuffer());
    }

    async sectors(sector, count) {
      const raw = await this.raw(sector, count), bytes = new Uint8Array(count * DATA);
      for (let i = 0; i < count; i++) bytes.set(raw.subarray(i * SECTOR + HEADER, i * SECTOR + HEADER + DATA), i * DATA);
      return bytes;
    }

    async explore(sector, size) {
      const bytes = await this.sectors(sector, Math.ceil(size / DATA));
      for (let at = 0; at < bytes.length;) {
        const length = bytes[at];
        if (!length) { at = (Math.floor(at / DATA) + 1) * DATA; continue; }
        const name = ascii(bytes.subarray(at + 33, at + 33 + bytes[at + 32])), start = u32(bytes, at + 2), weight = u32(bytes, at + 10);
        if (bytes[at + 25] & 2) { if (name > '\x01') await this.explore(start, weight); }
        else this.files.set(name.split(';')[0], { sector: start, size: weight });
        at += length;
      }
    }

    has(name) { return this.files.has(name); }

    async read(name) {
      const { sector, size } = this.files.get(name);
      return (await this.sectors(sector, Math.ceil(size / DATA))).subarray(0, size);
    }

    /** Movies and voices keep their sector headers. */
    readRaw(name) {
      const { sector, size } = this.files.get(name);
      return this.raw(sector, Math.ceil(size / DATA));
    }
  }

  /* ---------- MDEC pictures ---------- */

  const QUANTIZATION = [
    2, 16, 19, 22, 26, 27, 29, 34, 16, 16, 22, 24, 27, 29, 34, 37, 19, 22, 26, 27, 29, 34, 34, 38, 22, 22, 26, 27, 29, 34, 37, 40,
    22, 26, 27, 29, 32, 35, 40, 48, 26, 27, 29, 32, 35, 40, 48, 58, 26, 27, 29, 34, 38, 46, 56, 69, 27, 29, 35, 38, 46, 56, 69, 83];
  const ZIGZAG = [
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63];
  // The codes of MPEG-1 for each run of zeros, then for each level: value and length.
  const CODES = [
    [3, 2, 4, 4, 5, 5, 6, 7, 38, 8, 33, 8, 10, 10, 29, 12, 24, 12, 19, 12, 16, 12, 26, 13, 25, 13, 24, 13, 23, 13, 31, 14, 30, 14, 29, 14, 28, 14, 27, 14, 26, 14, 25, 14, 24, 14, 23, 14, 22, 14, 21, 14, 20, 14, 19, 14, 18, 14, 17, 14, 16, 14, 24, 15, 23, 15, 22, 15, 21, 15, 20, 15, 19, 15, 18, 15, 17, 15, 16, 15],
    [3, 3, 6, 6, 37, 8, 12, 10, 27, 12, 22, 13, 21, 13, 31, 15, 30, 15, 29, 15, 28, 15, 27, 15, 26, 15, 25, 15, 19, 16, 18, 16, 17, 16, 16, 16],
    [5, 4, 4, 7, 11, 10, 20, 12, 20, 13], [7, 5, 36, 8, 28, 12, 19, 13], [6, 5, 15, 10, 18, 12], [7, 6, 9, 10, 18, 13], [5, 6, 30, 12, 20, 16],
    [4, 6, 21, 12], [7, 7, 17, 12], [5, 7, 17, 13], [39, 8, 16, 13], [35, 8, 26, 16], [34, 8, 25, 16], [32, 8, 24, 16], [14, 10, 23, 16], [13, 10, 22, 16], [8, 10, 21, 16],
    [31, 12], [26, 12], [25, 12], [23, 12], [22, 12], [31, 13], [30, 13], [29, 13], [28, 13], [27, 13], [31, 16], [30, 16], [29, 16], [28, 16], [27, 16]];
  const END = 1 << 20, ESCAPE = 2 << 20;
  /** For the next 17 bits, sign included: length, run and level. */
  const LOOKUP = (() => {
    const table = new Int32Array(1 << 17), lengths = new Uint8Array(1 << 17), levels = new Int16Array(1 << 17);
    const put = (code, length, kind, level) => {
      const first = code << 17 - length, last = first + (1 << 17 - length);
      table.fill(kind, first, last); lengths.fill(length, first, last); levels.fill(level, first, last);
    };
    CODES.forEach((codes, run) => {
      for (let i = 0; i < codes.length; i += 2) for (const sign of [0, 1]) put(codes[i] << 1 | sign, codes[i + 1] + 1, run, (sign ? -1 : 1) * (i / 2 + 1));
    });
    put(2, 2, END, 0);
    put(1, 6, ESCAPE, 0);
    return { table, lengths, levels };
  })();
  const COSINES = Float32Array.from({ length: 64 }, (_, i) => Math.cos((2 * (i >> 3) + 1) * (i & 7) * Math.PI / 16) * (i & 7 ? .5 : Math.SQRT1_2 / 2));

  const isPicture = bytes => u16(bytes, 2) === 0x3800 && u16(bytes, 6) === 2;

  /** Decodes a picture: columns of 16 × 16 blocks, each with two colours and four lights. */
  function decodePicture(bytes, width, height) {
    const scale = u16(bytes, 4), { table, lengths, levels } = LOOKUP;
    let at = 8, buffer = 0, bits = 0;
    const peek = count => {
      while (bits < count) { buffer = (buffer & (1 << bits) - 1) * 65536 + (at + 1 < bytes.length ? u16(bytes, at) : 0); at += 2; bits += 16; }
      return Math.floor(buffer / 2 ** (bits - count)) & (1 << count) - 1;
    };
    const take = count => { const value = peek(count); bits -= count; buffer %= 2 ** bits; return value; };
    const signed = value => value << 22 >> 22;
    const coefficients = new Float32Array(64), half = new Float32Array(64), blocks = Array.from({ length: 6 }, () => new Float32Array(64));
    const readBlock = output => {
      coefficients.fill(0);
      coefficients[0] = signed(take(10)) * QUANTIZATION[0];
      for (let i = 0; ;) {
        const next = peek(17), kind = table[next];
        if (!lengths[next]) throw new Error('image illisible');
        bits -= lengths[next]; buffer %= 2 ** bits;
        if (kind === END) break;
        const run = kind === ESCAPE ? take(6) : kind, level = kind === ESCAPE ? signed(take(10)) : levels[next];
        i += run + 1;
        if (i > 63) break;
        const place = ZIGZAG[i];
        coefficients[place] = level * QUANTIZATION[place] * scale / 8;
      }
      for (let row = 0; row < 8; row++) for (let x = 0; x < 8; x++) {
        let sum = 0;
        for (let u = 0; u < 8; u++) sum += coefficients[row * 8 + u] * COSINES[x * 8 + u];
        half[row * 8 + x] = sum;
      }
      for (let x = 0; x < 8; x++) for (let y = 0; y < 8; y++) {
        let sum = 0;
        for (let v = 0; v < 8; v++) sum += half[v * 8 + x] * COSINES[y * 8 + v];
        output[y * 8 + x] = sum;
      }
    };
    const pixels = new Uint32Array(width * height), clamp = value => value < 0 ? 0 : value > 255 ? 255 : value;
    for (let left = 0; left < width; left += 16) for (let top = 0; top < height; top += 16) {
      blocks.forEach(readBlock);
      const [red, blue] = blocks;
      for (let y = 0; y < 16 && top + y < height; y++) for (let x = 0; x < 16 && left + x < width; x++) {
        const c = (y >> 1) * 8 + (x >> 1), cr = red[c], cb = blue[c], light = blocks[2 + (y >> 3) * 2 + (x >> 3)][(y & 7) * 8 + (x & 7)] + 128;
        pixels[(top + y) * width + left + x] = 0xff000000 | clamp(light + 1.772 * cb) << 16 | clamp(light - .3437 * cb - .7143 * cr) << 8 | clamp(light + 1.402 * cr);
      }
    }
    return { width, height, pixels };
  }

  /** The background of each camera. */
  function backgrounds(bytes) {
    const list = [];
    for (let at = 0; at + DATA <= bytes.length;) {
      let next = at + DATA, found = false;
      for (let i = 0; i < 63; i++) {
        const entry = at + i * 32, size = u32(bytes, entry + 4);
        if (ascii(bytes.subarray(entry, entry + 5)) === 'dummy' || !size) break;
        if (u32(bytes, entry) === 0 && isPicture(bytes.subarray(next, next + 8))) { list.push(bytes.subarray(next, next + size)); found = true; }
        next += Math.ceil(size / DATA) * DATA;
      }
      at = found ? next : at + DATA;
    }
    return list;
  }

  /* ---------- Sounds and movies ---------- */

  /** The sounds of the disc, 4 bits per value: returns one list of values per ear. */
  function decodeSound(sectors) {
    const first = sectors[0][19], stereo = first & 1, rate = first & 4 ? 18900 : 37800, ears = stereo ? 2 : 1;
    const output = Array.from({ length: ears }, () => new Float32Array(sectors.length * 18 * 8 * 28 / ears)), at = [0, 0], old = [[0, 0], [0, 0]];
    for (const sector of sectors) for (let group = 0; group < 18; group++) {
      const start = HEADER + group * 128;
      for (let unit = 0; unit < 8; unit++) {
        const parameter = sector[start + 4 + unit], shift = parameter & 15, filter = parameter >> 4 & 3, ear = stereo ? unit & 1 : 0, past = old[ear];
        const [k0, k1] = [[0, 0], [60, 0], [115, -52], [98, -55]][filter];
        for (let i = 0; i < 28; i++) {
          const byte = sector[start + 16 + i * 4 + (unit >> 1)], nibble = (unit & 1 ? byte >> 4 : byte & 15) << 28 >> 16;
          const value = Math.max(-32768, Math.min(32767, (nibble >> shift) + (past[0] * k0 + past[1] * k1 + 32 >> 6)));
          past[1] = past[0]; past[0] = value;
          output[ear][at[ear]++] = value / 32768;
        }
      }
    }
    return { rate, ears: output };
  }

  const isSound = sector => sector[18] & 4;

  /** The frames of a movie, and its sound. */
  function movie(raw) {
    const frames = [], sound = [];
    for (let at = 0; at + SECTOR <= raw.length; at += SECTOR) {
      const sector = raw.subarray(at, at + SECTOR);
      if (isSound(sector)) { sound.push(sector); continue; }
      const header = sector.subarray(HEADER);
      if (u16(header, 0) !== 0x160) continue;
      const chunk = u16(header, 4), number = u32(header, 8);
      if (!chunk) frames.push({ number, width: u16(header, 16), height: u16(header, 18), size: u32(header, 12), chunks: [], sector: at / SECTOR });
      frames.at(-1)?.chunks.push(header.subarray(32, DATA));
    }
    for (const frame of frames) {
      frame.data = () => {
        const bytes = new Uint8Array(frame.chunks.length * 2016);
        frame.chunks.forEach((chunk, i) => bytes.set(chunk, i * 2016));
        return bytes.subarray(0, frame.size);
      };
    }
    return { frames, sound: sound.length ? decodeSound(sound) : null };
  }

  return { Disc, backgrounds, decodePicture, decodeSound, movie, isPicture };
})();
if (typeof module !== 'undefined') module.exports = PlayStation;
