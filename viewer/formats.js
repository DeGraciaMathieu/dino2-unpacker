'use strict';
/* Reads the files of Dino Crisis 2. See the README for the formats. */
const Dino2 = (() => {
  const SECTOR = 0x800;
  const STAGE_ADDRESS = 0x5e0000;
  const LEVEL_HEIGHT = 1000;
  const DEPTH_UNIT = 12;

  const view = bytes => new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const align = (value, size) => Math.ceil(value / size) * size;

  function decompress(packed) {
    let out = new Uint8Array(Math.max(1024, packed.length * 4)), size = 0, source = 0;
    const reserve = extra => {
      if (size + extra <= out.length) return;
      const larger = new Uint8Array(Math.max(out.length * 2, size + extra));
      larger.set(out);
      out = larger;
    };
    while (source < packed.length) {
      let flags = packed[source++];
      for (let bit = 0; bit < 8 && source < packed.length; bit++, flags >>= 1) {
        reserve(20);
        if (flags & 1) { out[size++] = packed[source++]; continue; }
        const low = packed[source++], high = packed[source++];
        const distance = low | (high & 15) << 8, length = (high >> 4) + 2;
        if (!distance || distance > size) throw new Error('damaged data');
        for (let i = 0; i < length; i++, size++) out[size] = out[size - distance];
      }
    }
    return out.slice(0, size);
  }

  const isDirectoryEnd = (bytes, at) => String.fromCharCode(...bytes.subarray(at, at + 12)) === 'dummy header';

  function isArchive(bytes, offset = 0) {
    if (bytes.length < offset + SECTOR) return false;
    for (let entry = 0; entry < SECTOR; entry += 32) if (isDirectoryEnd(bytes, offset + entry)) return entry > 0;
    return false;
  }

  // The PlayStation gives other numbers to the compressed data and to the compressed textures.
  const CONSOLE_TYPES = { 7: 5, 8: 6 };

  function parseArchive(bytes, offset = 0, fromConsole = false) {
    if (!isArchive(bytes, offset)) return null;
    const data = view(bytes), entries = [];
    let payload = offset + SECTOR;
    for (let at = offset; !isDirectoryEnd(bytes, at); at += 32) {
      const written = data.getUint32(at, true), type = fromConsole ? CONSOLE_TYPES[written] ?? written : written, size = data.getUint32(at + 4, true);
      const stored = bytes.subarray(payload, payload + size);
      let unpacked = null;
      entries.push({
        type, address: data.getUint32(at + 8, true),
        width: data.getUint16(at + 12, true), height: data.getUint16(at + 14, true),
        get data() { return unpacked ??= type === 5 || type === 6 || type === 8 ? decompress(stored) : stored; },
      });
      payload += align(size, SECTOR);
    }
    return { entries, end: payload };
  }

  const isTexture = entry => entry.type === 1 || entry.type === 6;

  /** 16-bit colour to RGBA, as a little-endian 32-bit value. Zero is transparent. */
  function colour(value) {
    if (!value) return 0;
    const scale = component => (component & 31) * 255 / 31 | 0;
    return (255 << 24 | scale(value >> 10) << 16 | scale(value >> 5) << 8 | scale(value)) >>> 0;
  }

  const image = (width, height) => ({ width, height, pixels: new Uint32Array(width * height) });

  /** The video memory of the PlayStation: 2048 bytes by 512 lines. */
  class VideoMemory {
    constructor() { this.bytes = new Uint8Array(2048 * 512); this.used = new Uint8Array(2048 * 512); }

    upload(archive) {
      for (const entry of archive.entries) {
        const left = (entry.address & 0xffff) * 2, top = entry.address >>> 16;
        const put = (x, y, row) => {
          if (top + y >= 512 || left + x >= 2048) return;
          const at = (top + y) * 2048 + left + x, part = row.subarray(0, 2048 - left - x);
          this.bytes.set(part, at);
          this.used.fill(1, at, at + part.length);
        };
        if (isTexture(entry)) eachRow(entry, put);
        else if (entry.type === 2) {
          for (let y = 0; y < entry.height; y++) put(0, y, entry.data.subarray(y * entry.width * 2, (y + 1) * entry.width * 2));
        }
      }
      return this;
    }

    has(page, palette) {
      if (!this.used[(palette >> 6 & 511) * 2048 + (palette & 63) * 32]) return false;
      const start = (page & 16 ? 256 : 0) * 2048 + (page & 15) * 128;
      for (let y = 0; y < 256; y++) if (this.used[start + y * 2048]) return true;
      return false;
    }

    page(page, palette) {
      const result = image(256, 256), left = (page & 15) * 128, top = page & 16 ? 256 : 0;
      const small = (page >> 7 & 3) === 0, base = (palette >> 6 & 511) * 2048 + (palette & 63) * 32;
      const colours = Array.from({ length: small ? 16 : 256 }, (_, i) => colour(this.bytes[base + i * 2] | this.bytes[base + i * 2 + 1] << 8));
      for (let y = 0; y < 256; y++) {
        for (let x = 0; x < 256; x++) {
          const column = left + (small ? x >> 1 : x), value = column < 2048 ? this.bytes[(top + y) * 2048 + column] : 0;
          result.pixels[y * 256 + x] = colours[small ? (x & 1 ? value >> 4 : value & 15) : value];
        }
      }
      return result;
    }
  }

  /** Textures are cut in tiles of 64x32 bytes. */
  function eachRow(entry, callback) {
    const columns = Math.max(1, entry.width * 2 >> 6), data = entry.data;
    for (let tile = 0; (tile + 1) * SECTOR <= data.length; tile++) {
      const x = tile % columns * 64, y = (tile / columns | 0) * 32;
      for (let row = 0; row < 32 && y + row < entry.height; row++) {
        callback(x, y + row, data.subarray(tile * SECTOR + row * 64, tile * SECTOR + row * 64 + 64));
      }
    }
  }

  const grey = { data: Uint8Array.from({ length: 512 }, (_, i) => { const v = (i >> 1) >> 3, c = v | v << 5 | v << 10 | (i > 1 ? 0x8000 : 0); return i & 1 ? c >> 8 : c & 255; }) };

  function picture(texture, palette = grey) {
    const small = palette.data.length < 512, scale = small ? 2 : 1;
    const result = image(texture.width * 2 * scale, texture.height), source = palette.data;
    const colours = Array.from({ length: 256 }, (_, i) => i * 2 + 1 < source.length ? colour(source[i * 2] | source[i * 2 + 1] << 8) : 0);
    eachRow(texture, (left, y, row) => {
      for (let i = 0; i < 64; i++) {
        const x = (left + i) * scale;
        if (x + scale > result.width) break;
        const at = y * result.width + x;
        if (small) { result.pixels[at] = colours[row[i] & 15]; result.pixels[at + 1] = colours[row[i] >> 4]; }
        else result.pixels[at] = colours[row[i]];
      }
    });
    return result;
  }

  function screen(bytes) {
    const result = image(320, 240);
    for (let i = 0; i < 320 * 240; i++) result.pixels[i] = (colour(bytes[i * 2] | bytes[i * 2 + 1] << 8) | 0xff000000) >>> 0;
    return result;
  }

  const paletteOf = source => Uint32Array.from({ length: source.length >> 1 }, (_, i) => colour(source[i * 2] | source[i * 2 + 1] << 8));

  /** Picture stored row by row, one byte per pixel. */
  function linear(bytes, width, height, palette) {
    const result = image(width, height), colours = paletteOf(palette);
    for (let i = 0; i < width * height; i++) result.pixels[i] = colours[bytes[i]] ?? 0;
    return result;
  }

  /** The 128 letters of the game, 28x28 pixels each. */
  function font(bytes) {
    const result = image(16 * 28, 8 * 28);
    for (let i = 0; i < result.pixels.length; i++) {
      const letter = i / 784 | 0, pixel = i % 784, level = i & 1 ? bytes[i >> 1] >> 4 : bytes[i >> 1] & 15;
      result.pixels[((letter >> 4) * 28 + (pixel / 28 | 0)) * result.width + (letter & 15) * 28 + pixel % 28] = (level * 17 << 24 | 0xffffff) >>> 0;
    }
    return result;
  }

  /** The maps of the stages: two levels, often the same. */
  function maps(bytes) {
    const result = [], size = 0x10800;
    for (let at = 0; at + size <= bytes.length; at += size) {
      const palette = { data: bytes.subarray(at + 0x10000, at + 0x10020) };
      const levels = [0, 1].map(i => bytes.subarray(at + i * 0x8000, at + (i + 1) * 0x8000));
      const same = levels[0].every((value, i) => value === levels[1][i]);
      result.push((same ? [levels[0]] : levels).map(data => picture({ width: 64, height: 256, data }, palette)));
    }
    return result;
  }

  /** Every picture of an archive: textures with their palette, and screens. */
  function pictures(archive) {
    const result = [];
    let textures = [], palettes = [];
    const flush = () => {
      textures.forEach((texture, i) => result.push(picture(texture, palettes.length ? palettes[Math.min(i, palettes.length - 1)] : grey)));
      textures = []; palettes = [];
    };
    for (const entry of archive.entries) {
      if (isTexture(entry)) { if (palettes.length) flush(); textures.push(entry); }
      else if (entry.type === 2) palettes.push(entry);
      else if (entry.type === 5 && entry.data.length === 320 * 240 * 2) result.push(screen(entry.data));
      else if (entry.type === 5 && entry.data.length === 256 * 256 + 512) result.push(linear(entry.data, 256, 256, entry.data.subarray(-512)));
      else if (entry.type === 7) result.push(font(entry.data));
    }
    flush();
    return result;
  }

  const poseSize = bones => align(16 + bones * 6, 4);

  function findAnimations(block) {
    const data = view(block), result = [];
    const matches = (at, count, bones) => {
      const size = poseSize(bones);
      if (at + count * size > block.length) return false;
      let date = 0;
      for (let i = 0; i < count; i++) {
        const duration = data.getUint16(at + i * size + 6, true);
        if (data.getUint16(at + i * size + 4, true) !== (date & 0xffff) || !duration || duration > 600) return false;
        date += duration;
      }
      return true;
    };
    for (let at = 0; at + 16 <= block.length;) {
      const count = data.getUint32(at, true);
      let bones = 33;
      if (count > 2 && count <= 2000) for (bones = 2; bones <= 32 && !matches(at + 16, count, bones);) bones++;
      if (bones > 32) { at += 4; continue; }
      const poses = [];
      let date = 0;
      for (let i = 0; i < count; i++) {
        const pose = at + 16 + i * poseSize(bones), rotations = [];
        const s = offset => data.getInt16(pose + offset, true);
        for (let bone = 0; bone < bones; bone++) rotations.push([s(20 + bone * 6), s(18 + bone * 6), s(16 + bone * 6)]);
        const advance = rotations[0][1];
        rotations[0][1] = 0;
        poses.push({ date, duration: data.getUint16(pose + 6, true), root: [s(8), s(10), s(12)], advance, rotations });
        date += poses[i].duration;
      }
      result.push({ offset: at, bones, poses, duration: date });
      at += 16 + count * poseSize(bones);
    }
    return result;
  }

  function findModels(block, address) {
    const data = view(block), result = [], animations = findAnimations(block);
    for (let at = 0; at + 28 <= block.length;) {
      const [vertices, normals, triangles, quads] = [0, 4, 8, 12].map(i => data.getUint32(at + i, true) - address);
      const triangleCount = data.getUint16(at + 16, true), quadCount = data.getUint16(at + 18, true), bones = data.getUint32(at + 20, true);
      const end = quads + quadCount * 16;
      if (!(bones > 0 && bones <= 64 && vertices === at + 28 + bones * 20 && normals > vertices && triangles - normals === normals - vertices &&
            (normals - vertices) % 8 === 0 && quads === triangles + triangleCount * 12 && end <= block.length && triangleCount + quadCount)) {
        at += 4;
        continue;
      }
      const model = { offset: at, page: data.getUint16(at + 24, true), palette: data.getUint16(at + 26, true), bones: [], vertices: [], triangles: [], animations: animations.filter(a => a.bones === bones) };
      const vector = offset => [0, 2, 4].map(i => data.getInt16(offset + i, true));
      for (let i = 0; i < bones; i++) {
        const bone = at + 28 + i * 20, parent = block[bone + 6];
        model.bones.push({ offset: vector(bone), parent: parent === 255 || parent >= i ? -1 : parent });
      }
      for (let i = vertices; i < normals; i += 8) {
        const bone = data.getUint16(i + 6, true);
        model.vertices.push({ position: vector(i), normal: vector(i + normals - vertices).map(v => -v / 4096), bone: bone < bones ? bone : 0 });
      }
      const corner = (face, corners, index, uv) => [data.getUint16(face + index * 2, true), block[face + corners * 2 + uv * 2], block[face + corners * 2 + uv * 2 + 1]];
      for (let i = 0; i < triangleCount; i++) {
        const face = triangles + i * 12;
        model.triangles.push([corner(face, 3, 0, 1), corner(face, 3, 1, 2), corner(face, 3, 2, 0)]);
      }
      for (let i = 0; i < quadCount; i++) {
        const face = quads + i * 16, c = index => corner(face, 4, index, index);
        model.triangles.push([c(0), c(1), c(2)], [c(1), c(3), c(2)]);
      }
      result.push(model);
      at = end;
    }
    return result;
  }

  /* Scripts: a stack machine described in the README. */
  const LOAD = 1, COMPUTE = 3, RETURN = 4, PUSH = 5, JUMP = 7, CALL = 8, DOOR = 0x30, SPEAK = 0x42, SET_CAMERA = 0x4a;
  const SIZES = { 1: 6, 2: 6, 3: 6, 5: 4, 6: 4, 7: 4, 8: 4 };
  const LETTERS = { 0: ' ', 3: ',', 4: '.', 5: '.', 7: '…', 8: '“', 9: '”', 0x4000: '\n', 0x5000: '\n' };

  function parseScript(block, start) {
    const data = view(block), base = start + 0x1c, u16 = at => data.getUint16(base + at, true), u32 = at => data.getUint32(base + at, true);
    const size = data.getUint32(start + 12, true), constants = Array.from({ length: data.getUint16(start, true) }, (_, i) => u32(size + i * 4));
    const code = new Map(), branches = [];
    for (let at = 0, end = size; at < end; at += 4) { branches.push(u32(at)); end = Math.min(end, u32(at)); }
    while (branches.length) {
      for (let at = branches.pop(); !code.has(at);) {
        const word = u16(at), operation = word & 255, variant = word >> 8, length = SIZES[operation] ?? 2;
        const operands = Array.from({ length: length / 2 - 1 }, (_, i) => u16(at + 2 + i * 2));
        code.set(at, { operation, variant, operands, length });
        if (operation === RETURN) break;
        if (operation === JUMP) { branches.push(at + (operands[0] << 16 >> 16)); if (!variant) break; }
        at += length;
      }
    }

    const offsets = [...code.keys()].sort((a, b) => a - b), used = new Set(), cameras = new Set(), loaded = [], doors = [], voices = [];
    let stack = [], computed = false;
    offsets.forEach((at, i) => {
      const { operation, variant, operands } = code.get(at), next = code.get(offsets[i + 1]);
      if (operation === PUSH) {
        if (variant === 6) used.add(constants[operands[0]]);
        stack.push(variant === 0 ? operands[0] : variant === 6 ? constants[operands[0]] : null);
      } else if (operation === LOAD && (operands[0] & 255) === 0) loaded.push(operands[1]);
      else if (operation === COMPUTE && !variant && (operands[0] & 255) === 255) stack = stack.slice(0, Math.max(0, stack.length - operands[1]));
      else if (operation === RETURN) stack = [];
      else if (operation > CALL) {
        const count = next?.operation === COMPUTE ? next.operands[1] : 0, values = count ? stack.slice(-count) : [];
        if (operation === DOOR) doors.push(values[15]);
        if (operation === SPEAK) voices.push(values[1]);
        if (operation === SET_CAMERA) values[0] === null ? computed = true : cameras.add(values[0]);
      }
    });
    if (computed) loaded.forEach(camera => cameras.add(camera)); // the number comes from a register

    const texts = [], last = offsets.at(-1);
    for (let at = last + code.get(last).length, from = at, text = ''; at < size; at += 2) {
      const letter = u16(at);
      if (letter !== 0xf000) { text += LETTERS[letter] ?? (letter > 0x20 && letter < 0x7f ? String.fromCharCode(letter) : ''); continue; }
      if (/[a-z].*[a-z]/is.test(text)) texts.push({ text: text.trim(), shown: [...used].some(offset => offset >= from && offset <= at) });
      text = '';
      from = at + 2;
    }
    return { cameras, doors, voices, texts };
  }

  function parseStage(block) {
    const data = view(block), section = i => data.getUint32(i * 4, true) - STAGE_ADDRESS;
    const s = at => data.getInt16(at, true), point = at => [s(at), s(at + 2)], stage = { cameras: [], walls: [], zones: [] };
    const cameras = section(9), walls = section(2), zones = section(3);
    for (let i = 1; i <= data.getUint16(cameras + 4, true); i++) {
      const at = cameras + i * 16;
      stage.cameras.push({ position: [s(at), s(at + 2), s(at + 4)], focal: s(at + 6), target: [s(at + 8), s(at + 10), s(at + 12)] });
    }
    for (let i = 0; i < block[walls]; i++) {
      const at = walls + data.getUint32(walls + 8 + i * 4, true), size = block[at + 1] + 1;
      stage.walls.push({
        flags: block[at],
        levels: data.getUint32(at + 4, true) & 0xffff,
        solid: Array.from({ length: size - 1 }, (_, j) => (data.getUint32(at + 8 + j * 4, true) & 1) === 1),
        points: Array.from({ length: size }, (_, j) => point(at + 4 + size * 4 + j * 4)),
      });
    }
    for (let i = 0; i < data.getUint32(zones, true); i++) {
      const at = zones + 4 + i * 44, four = start => [0, 1, 2, 3].map(j => point(at + start + j * 4));
      stage.zones.push({ camera: block[at + 4], level: block[at + 6], enter: four(12), leave: four(28) });
    }
    stage.script = parseScript(block, section(5));
    stage.cameras.forEach((camera, i) => { camera.shown = stage.script.cameras.has(i) || stage.zones.some(zone => zone.camera === i); });
    return stage;
  }

  /** Backgrounds of a stage: the JPEG, and the pieces to draw over the characters. */
  function parseBackgrounds(bytes) {
    const result = [];
    for (let offset = 0, archive; (archive = parseArchive(bytes, offset)); offset = archive.end) {
      const [list, jpeg, , pixels] = archive.entries.map(entry => entry);
      const background = { jpeg: jpeg.data, pieces: [] };
      if (pixels && pixels.type === 0) {
        const positions = view(list.data), source = decompress(pixels.data);
        for (let i = 0; i < positions.getUint32(0, true); i++) {
          const piece = image(16, 16);
          for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
            const at = i * 648 + ((y + 1) * 18 + x + 1) * 2, value = source[at] | source[at + 1] << 8;
            piece.pixels[y * 16 + x] = value & 0x8000 ? (colour(value) | 0xff000000) >>> 0 : 0;
          }
          background.pieces.push({ x: list.data[4 + i * 4] * 16, y: list.data[5 + i * 4] * 16, depth: positions.getUint16(6 + i * 4, true) * DEPTH_UNIT, image: piece });
        }
      }
      if (pixels?.type === 8) background.sprites = linear(pixels.data, pixels.width * 2, pixels.height, archive.entries[2].data);
      result.push(background);
    }
    return result;
  }

  function findSounds(bytes) {
    const data = view(bytes), result = [];
    for (let at = 0; at + 12 < bytes.length; at++) {
      if (bytes[at] === 82 && data.getUint32(at) === 0x52494646 && data.getUint32(at + 8) === 0x57415645) {
        const size = data.getUint32(at + 4, true) + 8;
        result.push(bytes.subarray(at, at + size));
        at += size - 1;
      }
    }
    return result;
  }

  return { STAGE_ADDRESS, LEVEL_HEIGHT, DEPTH_UNIT, VideoMemory, isArchive, parseArchive, pictures, screen, maps, findModels, findAnimations, parseStage, parseBackgrounds, findSounds };
})();
if (typeof module !== 'undefined') module.exports = Dino2;
