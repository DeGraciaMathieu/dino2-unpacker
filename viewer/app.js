'use strict';
const $ = id => document.getElementById(id);
const TICKS = 60;

/* ---------- Files ---------- */

const files = new Map();
const cache = new Map();

async function bytesOf(name) {
  const file = files.get(name);
  return file ? new Uint8Array(await file.arrayBuffer()) : null;
}

/** Remembers the last results, so that moving back and forth is immediate. */
async function remember(key, compute) {
  if (cache.has(key)) return cache.get(key);
  const value = await compute();
  cache.set(key, value);
  if (cache.size > 80) cache.delete(cache.keys().next().value);
  return value;
}

const archiveOf = name => remember('archive ' + name, async () => {
  const bytes = await bytesOf(name);
  return bytes && Dino2.parseArchive(bytes);
});

const modelsOf = name => remember('models ' + name, async () => {
  const archive = await archiveOf(name);
  return archive ? archive.entries.filter(entry => entry.type === 5).flatMap(entry => Dino2.findModels(entry.data, entry.address)) : [];
});

/** Files that may hold the texture of a model, the best ones first. */
function textureFiles(name) {
  const list = [name], base = name.replace('.DAT', '');
  if (/^E.\w$/.test(base)) for (const variant of '0123') list.push(`E${base[1]}${variant}.TEX`);
  if (base.startsWith('WEP_P')) list.push(`WP${base[5]}${base[7]}A.DAT`);
  if (base.startsWith('KOF_P')) list.push(`E${base[5]}${base[6]}.TEX`, `E${base[5]}0.TEX`, `E${base[5]}${base[6]}.DAT`, `E${base[5]}0.DAT`);
  if (base === 'M_TITLE') list.push('M_P02.TEX');
  return [...list, 'CORE.DAT', 'WP00A.DAT', 'WP10A.DAT'].filter(file => files.has(file));
}

async function skinsOf(name, model) {
  const skins = [];
  for (const file of textureFiles(name)) {
    if (skins.length && !file.endsWith('.TEX')) break;
    const archive = await archiveOf(file);
    if (!archive) continue;
    const memory = new Dino2.VideoMemory().upload(archive);
    if (memory.has(model.page, model.palette)) skins.push({ file, image: memory.page(model.page, model.palette) });
  }
  return skins;
}

const GREY = { width: 1, height: 1, pixels: new Uint32Array([0xffb0b0b0]) };

$('folder').addEventListener('change', event => load([...event.target.files]));
document.addEventListener('dragover', event => event.preventDefault());
document.addEventListener('drop', event => event.preventDefault());

async function load(list) {
  const track = list.length < 5 && list.find(({ name, size }) => /\.(bin|img)$/i.test(name) && size > 1e8);
  if (track) return openDisc(track);
  for (const file of list) {
    const voice = /speech/i.test(file.webkitRelativePath || '') && /^\d{4}\.dat$/i.test(file.name);
    files.set(voice ? `VOIX ${file.name.slice(0, 4)}` : file.name.toUpperCase(), file);
  }
  if (!files.has('ST101.DBS') || !files.has('WEP_P002.DAT')) {
    files.clear();
    $('status').textContent = 'Ce dossier ne contient pas les fichiers du jeu. Cherchez celui qui contient ST101.DBS.';
    return;
  }
  $('status').textContent = 'Chargement…';
  try {
    await explorer.start();
    $('welcome').hidden = true;
    $('tabs').hidden = false;
    show('explore');
  } catch (error) {
    $('status').textContent = `Lecture impossible : ${error.message}`;
    throw error;
  }
}

/* ---------- Tabs ---------- */

const started = {};
function show(name) {
  document.querySelectorAll('.tab').forEach(tab => { tab.hidden = tab.id !== name; });
  document.querySelectorAll('#tabs button').forEach(button => button.classList.toggle('active', button.dataset.tab === name));
  explorer.active = name === 'explore';
  gallery.active = name === 'models';
  if (started[name]) return;
  started[name] = true;
  ({ models: () => gallery.start(), pictures: startPictures, sounds: startSounds, unseen: startUnseen, disc: startDisc })[name]?.();
}
$('tabs').addEventListener('click', event => event.target.dataset.tab && show(event.target.dataset.tab));

const option = (value, text = value) => Object.assign(document.createElement('option'), { value, textContent: text });

/* ---------- Characters ---------- */

const CHARACTERS = [
  { name: 'Regina', file: 'WEP_P002.DAT', idle: 20, walk: 21, run: 22 },
  { name: 'Dylan', file: 'WEP_P101.DAT', idle: 20, walk: 21, run: 22 },
  { name: 'Vélociraptor', file: 'E00.DAT', idle: 2, walk: 0, run: 1 },
  { name: 'Oviraptor', file: 'E90.DAT', idle: 3, walk: 9, run: 10 },
  { name: 'Compsognathus', file: 'EA0.DAT', idle: 0, walk: 9, run: 2 },
  { name: 'Allosaure', file: 'E60.DAT', idle: 0, walk: 5, run: 10 },
  { name: 'Tyrannosaure', file: 'E10.DAT', idle: 5, walk: 0, run: 1 },
  { name: 'Giganotosaure', file: 'E40.DAT', idle: 1, walk: 0, run: 2 },
];

/** Speed, in units per tick: the median, because the distance restarts at each loop. */
function speedOf(animation) {
  const speeds = animation.poses.slice(1).map((pose, i) => (pose.advance - animation.poses[i].advance) / animation.poses[i].duration);
  return speeds.sort((a, b) => a - b)[speeds.length >> 1] || 0;
}

class Actor {
  static async create(renderer, description) {
    const actor = new Actor(), [model] = await modelsOf(description.file), skins = await skinsOf(description.file, model);
    actor.model = model;
    actor.texture = renderer.texture(skins[0]?.image ?? GREY);
    for (const move of ['idle', 'walk', 'run']) actor[move] = model.animations[description[move]];
    actor.position = [0, 0, 0];
    actor.heading = 0;
    actor.date = 0;
    actor.play('idle');
    return actor;
  }

  play(move) {
    if (this.move === move) return;
    this.move = move;
    this.date = 0;
  }

  /** Advances the animation, and returns the distance to cover. */
  tick(ticks) {
    const animation = this[this.move];
    this.date = (this.date + ticks) % animation.duration;
    return this.move === 'idle' ? 0 : speedOf(animation) * ticks;
  }

  draw(renderer) {
    renderer.drawModel(this.model, this.texture, poseModel(this.model, poseAt(this[this.move], this.date), this.position, this.heading));
  }
}

/* ---------- Geometry seen from above ---------- */

const inside = ([x, z], polygon) => polygon.reduce((result, [x1, z1], i) => {
  const [x2, z2] = polygon[(i + polygon.length - 1) % polygon.length];
  return (z1 > z) !== (z2 > z) && x < (x2 - x1) * (z - z1) / (z2 - z1) + x1 ? !result : result;
}, false);

const center = polygon => [0, 1].map(axis => polygon.reduce((sum, point) => sum + point[axis], 0) / polygon.length);

/** Walls only stop who comes from their inner side: one may enter an area but not leave it. */
function blocked(from, to, walls, level) {
  const side = (a, b, c) => (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
  return walls.some(({ levels, solid, points }) => levels >> level & 1 && points.some((a, i) => {
    const b = points[i + 1];
    return b && solid[i] && side(a, b, from) >= 0 && side(a, b, to) < 0 && side(from, to, a) * side(from, to, b) < 0;
  }));
}

/** Whether one can stand at a point, and how many areas contain it. */
function standing(point, walls, level) {
  let areas = 0;
  for (const { flags, levels, points } of walls) {
    if (!(levels >> level & 1) || !inside(point, points)) continue;
    if (!(flags & 0x40)) return 0;
    areas++;
  }
  return areas;
}

/* ---------- Explorer ---------- */

const explorer = {
  active: false,
  keys: new Set(),

  async start() {
    this.renderer = new Renderer($('scene'));
    const stages = [...files.keys()].filter(name => /^ST\w{3}\.DBS$/.test(name)).map(name => name.slice(0, 5)).sort();
    $('stage').append(...stages.map(name => option(name, `${name} (chapitre ${name[2]})`)));
    CHARACTERS.forEach(({ name, file }, i) => files.has(file) && $('character').append(option(i, name)));
    $('stage').addEventListener('change', () => this.enter($('stage').value));
    $('character').addEventListener('change', () => this.become(+$('character').value));
    $('previous').addEventListener('click', () => this.jump(-1));
    $('next').addEventListener('click', () => this.jump(1));
    $('raptor').addEventListener('change', () => this.releaseRaptor());
    $('map').addEventListener('click', event => this.teleport(event));
    addEventListener('keydown', event => this.key(event, true));
    addEventListener('keyup', event => this.key(event, false));
    addEventListener('blur', () => this.keys.clear());
    await this.become(0);
    $('stage').value = files.has('ST10B.DBS') ? 'ST10B' : stages[0];
    await this.enter($('stage').value);
    let last = performance.now();
    const loop = now => {
      const ticks = Math.min(6, (now - last) * TICKS / 1000);
      last = now;
      if (this.active && this.background) { this.update(ticks); this.draw(); }
      requestAnimationFrame(loop);
    };
    requestAnimationFrame(loop);
  },

  key(event, down) {
    if (!this.active || /^(SELECT|INPUT)$/.test(document.activeElement?.tagName)) return;
    const names = { ArrowUp: 'up', ArrowDown: 'down', ArrowLeft: 'left', ArrowRight: 'right', KeyW: 'up', KeyS: 'down', KeyA: 'left', KeyD: 'right', ShiftLeft: 'slow', ShiftRight: 'slow' };
    const name = names[event.code];
    if (!name) return;
    event.preventDefault();
    if (down) $('hint').hidden = true;
    this.keys[down ? 'add' : 'delete'](name);
  },

  async become(index) {
    const next = await Actor.create(this.renderer, CHARACTERS[index]);
    if (this.player) { next.position = this.player.position; next.heading = this.player.heading; }
    this.player = next;
    $('scene').focus();
  },

  async releaseRaptor() {
    this.raptor = null;
    if (!$('raptor').checked) return;
    const raptor = await Actor.create(this.renderer, CHARACTERS[2]);
    const [x, y, z] = this.player.position;
    raptor.position = [x - Math.sin(this.player.heading) * 4000, y, z - Math.cos(this.player.heading) * 4000];
    this.raptor = raptor;
  },

  async enter(name) {
    const token = this.token = Symbol(name);
    const [archive, bytes] = await Promise.all([archiveOf(name + '.DAT'), bytesOf(name + '.DBS')]);
    const block = archive.entries.find(entry => entry.type === 5 && entry.address === Dino2.STAGE_ADDRESS);
    const stage = Dino2.parseStage(block.data), backgrounds = Dino2.parseBackgrounds(bytes);
    if (token !== this.token) return;
    Object.assign(this, { name, stage, backgrounds });
    this.zone = null;
    this.camera = -1;
    if (stage.zones.length) this.goTo(stage.zones.find(zone => zone.camera > 0) ?? stage.zones[0]);
    else await this.look(0);
    $('scene').focus();
  },

  /** The best place to stand in front of a camera. */
  placeIn(zone) {
    const { walls, cameras } = this.stage, y = -zone.level * Dino2.LEVEL_HEIGHT;
    this.renderer.setCamera(cameras[zone.camera]);
    let best = center(zone.enter), score = -Infinity;
    for (const polygon of [zone.enter, zone.leave]) {
      const [xs, zs] = [0, 1].map(axis => polygon.map(point => point[axis]));
      const [x0, x1, z0, z1] = [Math.min(...xs), Math.max(...xs), Math.min(...zs), Math.max(...zs)];
      for (let i = 1; i < 30; i++) for (let j = 1; j < 30; j++) {
        const point = [x0 + (x1 - x0) * i / 30, z0 + (z1 - z0) * j / 30];
        const areas = inside(point, polygon) ? standing(point, walls, zone.level) : 0;
        if (!areas) continue;
        const [sx, sy, , depth] = this.renderer.project([point[0], y - 600, point[1]]);
        const seen = depth > 2500 && Math.abs(sx / depth) < .7 && Math.abs(sy / depth) < .7;
        const value = areas * 10 + (seen ? 1000 : 0) - Math.hypot(sx / depth, sy / depth) * 8 - depth / 4000;
        if (value > score) { score = value; best = point; }
      }
    }
    return best;
  },

  goTo(zone) {
    const [x, z] = this.placeIn(zone);
    this.level = zone.level;
    this.player.position = [x, -zone.level * Dino2.LEVEL_HEIGHT, z];
    const [tx, tz] = center(zone.leave);
    this.player.heading = Math.atan2(tx - x, tz - z);
    this.select(zone);
    if ($('raptor').checked) this.releaseRaptor();
  },

  select(zone) {
    this.zone = zone;
    this.level = zone.level;
    this.look(zone.camera);
  },

  async look(index) {
    if (index === this.camera || !this.backgrounds[index]) return;
    this.camera = index;
    const token = this.lookToken = Symbol(index), { jpeg, pieces } = this.backgrounds[index];
    const bitmap = await createImageBitmap(new Blob([jpeg], { type: 'image/jpeg' }));
    if (token !== this.lookToken) return;
    for (const texture of [this.background, this.sheet?.texture]) if (texture) this.renderer.release(texture);
    this.background = this.renderer.texture(bitmap, true);
    this.sheet = null;
    if (pieces.length) {
      const columns = 16, rows = 2 ** Math.ceil(Math.log2(Math.ceil(pieces.length / columns)));
      const sheet = { width: columns * 16, height: rows * 16, pixels: new Uint32Array(columns * rows * 256) };
      pieces.forEach((piece, i) => {
        for (let y = 0; y < 16; y++) sheet.pixels.set(piece.image.pixels.subarray(y * 16, y * 16 + 16), ((i / columns | 0) * 16 + y) * sheet.width + i % columns * 16);
      });
      this.sheet = { texture: this.renderer.texture(sheet), pieces, columns, rows };
    }
    this.shown = index;
    $('where').textContent = `${this.name}, caméra ${index + 1} sur ${this.backgrounds.length}`;
  },

  /** Goes to a place seen by the previous or the next camera. */
  jump(step) {
    const count = this.backgrounds.length, camera = (this.camera + step + count) % count;
    const zone = this.stage.zones.find(z => z.camera === camera);
    if (zone) this.goTo(zone);
    else this.look(camera);
  },

  move(actor, distance) {
    const [x, y, z] = actor.position, dx = Math.sin(actor.heading) * distance, dz = Math.cos(actor.heading) * distance;
    const walls = actor === this.player && $('walls').checked ? this.stage.walls : [];
    // Slides along the walls when the way ahead is blocked.
    for (const [a, b] of [[dx, dz], [dx, 0], [0, dz]]) {
      const reach = 1 + 250 / (Math.hypot(a, b) || 1);
      if (blocked([x, z], [x + a * reach, z + b * reach], walls, this.level)) continue;
      actor.position = [x + a, y, z + b];
      return;
    }
  },

  update(ticks) {
    const { player, keys } = this, has = name => keys.has(name) ? 1 : 0;
    let forward = has('up') - has('down');
    const side = has('right') - has('left');
    if ($('direct').checked) {
      if (forward || side) {
        const { position, target } = this.stage.cameras[this.camera], view = Math.atan2(target[0] - position[0], target[2] - position[2]);
        const wanted = view + Math.atan2(side, forward), turn = Math.atan2(Math.sin(wanted - player.heading), Math.cos(wanted - player.heading));
        player.heading += Math.sign(turn) * Math.min(Math.abs(turn), .15 * ticks);
        forward = 1;
      }
    } else player.heading += side * .045 * ticks;

    player.play(forward ? (keys.has('slow') || forward < 0 ? 'walk' : 'run') : 'idle');
    const distance = player.tick(ticks * (forward < 0 ? -1 : 1));
    if (player.date < 0) player.date += player[player.move].duration;
    if (forward) this.move(player, distance);
    const height = -this.level * Dino2.LEVEL_HEIGHT;
    player.position[1] += (height - player.position[1]) * Math.min(1, .15 * ticks);

    if (this.raptor) {
      const { raptor } = this, dx = player.position[0] - raptor.position[0], dz = player.position[2] - raptor.position[2], gap = Math.hypot(dx, dz);
      raptor.heading = Math.atan2(dx, dz);
      raptor.play(gap > 3500 ? 'run' : gap > 1900 ? 'walk' : 'idle');
      this.move(raptor, raptor.tick(ticks));
      raptor.position[1] = player.position[1];
    }
    this.chooseCamera();
  },

  /** A zone is selected by its first area, and kept as long as its second one is not left. */
  chooseCamera() {
    const at = [this.player.position[0], this.player.position[2]], { zones } = this.stage;
    const candidates = zones.filter(zone => zone !== this.zone && zone.camera !== this.camera && inside(at, zone.enter));
    const next = candidates.find(zone => zone.level === this.level) ?? (this.zone && inside(at, this.zone.leave) ? null : candidates[0]);
    if (next && !(this.zone && inside(at, this.zone.enter))) return this.select(next);
    if (this.zone && !inside(at, this.zone.leave)) {
      const other = zones.find(zone => zone !== this.zone && zone.level === this.level && inside(at, zone.leave));
      if (other) this.select(other);
    }
  },

  draw() {
    const { renderer } = this;
    renderer.clear();
    if (this.shown === undefined || !this.stage.cameras[this.shown]) return;
    renderer.setCamera(this.stage.cameras[this.shown]);
    renderer.drawBackground(this.background);
    if (this.sheet && $('layers').checked) renderer.drawPieces(this.sheet.texture, this.sheet.pieces, this.sheet.columns, this.sheet.rows);
    this.player.draw(renderer);
    this.raptor?.draw(renderer);
    if ($('lines').checked) this.drawWalls();
    this.drawMap();
  },

  drawWalls() {
    this.white ??= this.renderer.texture({ width: 1, height: 1, pixels: new Uint32Array([0xff3030ff]) });
    const v = [], y = this.player.position[1];
    for (const { points, levels } of this.stage.walls) {
      if (!(levels >> this.level & 1)) continue;
      points.slice(1).forEach((b, i) => {
        const a = points[i], steps = Math.ceil(Math.hypot(b[0] - a[0], b[1] - a[1]) / 400);
        for (let s = 0; s < steps; s++) {
          const [p, q] = [s / steps, (s + 1) / steps].map(t => [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t]);
          for (const [[x, z], lift] of [[p, 0], [q, 0], [p, 50], [q, 0], [q, 50], [p, 50]]) v.push(...this.renderer.project([x, y - lift, z]), 0, 0, 1);
        }
      });
    }
    this.renderer.draw(this.white, v);
  },

  drawMap() {
    const canvas = $('map'), context = canvas.getContext('2d'), { walls, zones, cameras } = this.stage;
    if (this.mapStage !== this.stage) {
      this.mapStage = this.stage;
      const all = walls.flatMap(wall => wall.points);
      const [xs, zs] = [0, 1].map(axis => all.map(point => point[axis])), low = [Math.min(...xs), Math.min(...zs)];
      const size = Math.max(Math.max(...xs) - low[0], Math.max(...zs) - low[1], 1) * 1.1;
      const middle = [(Math.max(...xs) + low[0]) / 2, (Math.max(...zs) + low[1]) / 2];
      this.toMap = ([x, z]) => [((x - middle[0]) / size + .5) * canvas.width, (.5 - (z - middle[1]) / size) * canvas.height];
      this.fromMap = (x, y) => [(x - .5) * size + middle[0], (.5 - y) * size + middle[1]];
    }
    const path = points => { context.beginPath(); points.forEach(point => context.lineTo(...this.toMap(point))); };
    context.clearRect(0, 0, canvas.width, canvas.height);
    if (this.zone) { context.fillStyle = '#8fd14f22'; path(this.zone.leave); context.fill(); }
    context.strokeStyle = '#9aa691';
    walls.forEach(wall => { context.globalAlpha = wall.levels >> this.level & 1 ? 1 : .25; path(wall.points); context.stroke(); });
    context.globalAlpha = 1;
    const dot = (point, colour, radius) => { context.fillStyle = colour; context.beginPath(); context.arc(...point, radius, 0, 7); context.fill(); };
    cameras.forEach(({ position }, i) => dot(this.toMap([position[0], position[2]]), i === this.camera ? '#ffd166' : '#5a6653', i === this.camera ? 5 : 3));
    for (const [actor, colour] of [[this.raptor, '#ff6b5e'], [this.player, '#8fd14f']]) {
      if (!actor) continue;
      const at = this.toMap([actor.position[0], actor.position[2]]);
      dot(at, colour, 5);
      context.strokeStyle = colour;
      context.beginPath();
      context.moveTo(...at);
      context.lineTo(at[0] + Math.sin(actor.heading) * 14, at[1] - Math.cos(actor.heading) * 14);
      context.stroke();
    }
  },

  teleport(event) {
    const { left, top, width, height } = $('map').getBoundingClientRect();
    const at = this.fromMap((event.clientX - left) / width, (event.clientY - top) / height);
    const { zones } = this.stage, zone = zones.find(z => inside(at, z.enter)) ?? zones.find(z => inside(at, z.leave));
    this.player.position = [at[0], this.player.position[1], at[1]];
    if (zone) this.select(zone);
    $('scene').focus();
  },
};

/* ---------- Models ---------- */

const gallery = {
  active: false,

  async start() {
    this.renderer = new Renderer($('model'));
    this.angle = [.9, .2];
    this.zoom = 1;
    const names = [...files.keys()].filter(name => name.endsWith('.DAT')).sort();
    this.entries = [];
    for (const [i, name] of names.entries()) {
      $('modelInfo').textContent = `Recherche des modèles : ${Math.round(i / names.length * 100)} %`;
      (await modelsOf(name)).forEach((model, index) => this.entries.push({ name, index, faces: model.triangles.length }));
      if (i % 8 === 0) this.list();
    }
    this.list();
    $('search').addEventListener('input', () => this.list());
    $('modelList').addEventListener('change', () => this.open(this.entries[+$('modelList').value]));
    $('skin').addEventListener('change', () => { this.texture = this.renderer.texture(this.skins[+$('skin').value].image); });
    $('animation').addEventListener('change', () => { this.date = 0; });
    const canvas = $('model');
    canvas.addEventListener('pointerdown', event => canvas.setPointerCapture(event.pointerId));
    canvas.addEventListener('pointermove', event => {
      if (!event.buttons) return;
      this.angle[0] -= event.movementX * .01;
      this.angle[1] = Math.max(-1.4, Math.min(1.4, this.angle[1] + event.movementY * .01));
    });
    canvas.addEventListener('wheel', event => { event.preventDefault(); this.zoom = Math.max(.3, Math.min(4, this.zoom * Math.exp(event.deltaY * .001))); }, { passive: false });
    await this.open(this.entries.find(entry => entry.name === 'E10.DAT') ?? this.entries[0]);
    let last = performance.now();
    const loop = now => {
      this.date += Math.min(6, (now - last) * TICKS / 1000);
      last = now;
      if (this.active && this.model) this.draw();
      requestAnimationFrame(loop);
    };
    requestAnimationFrame(loop);
  },

  list() {
    const filter = $('search').value.toUpperCase(), selected = $('modelList').value;
    $('modelList').replaceChildren(...this.entries.flatMap(({ name, index, faces }, i) =>
      name.includes(filter) ? [option(i, `${name.replace('.DAT', '')}${index ? ` n° ${index + 1}` : ''} (${faces} faces)`)] : []));
    $('modelList').value = selected;
  },

  async open(entry) {
    $('modelList').value = this.entries.indexOf(entry);
    const model = (await modelsOf(entry.name))[entry.index];
    this.skins = await skinsOf(entry.name, model);
    if (!this.skins.length) this.skins = [{ file: 'aucune', image: GREY }];
    $('skin').replaceChildren(...this.skins.map(({ file }, i) => option(i, file)));
    this.texture = this.renderer.texture(this.skins[0].image);
    $('animation').replaceChildren(option(-1, 'Aucune'), ...model.animations.map((animation, i) => option(i, `${i + 1} (${(animation.duration / TICKS).toFixed(1)} s)`)));
    $('animation').value = model.animations.length ? 0 : -1;
    $('modelInfo').textContent = `${model.vertices.length} points, ${model.triangles.length} faces, ${model.bones.length} os, ${model.animations.length} animations`;
    const { points } = poseModel(model, null), used = [...new Set(model.triangles.flat().map(([index]) => index))].map(index => points[index]);
    const bounds = [0, 1, 2].map(axis => { const values = used.map(point => point[axis]); return [Math.min(...values), Math.max(...values)]; });
    this.center = bounds.map(([low, high]) => (low + high) / 2);
    this.size = Math.hypot(...bounds.map(([low, high]) => high - low));
    this.date = 0;
    this.model = model;
  },

  draw() {
    const { renderer, model, angle: [turn, tilt], center: target, size } = this, distance = size * 1.5 * this.zoom, scale = Math.max(1, 1500 / size);
    const animation = model.animations[+$('animation').value], pose = animation && poseAt(animation, this.date % animation.duration);
    const posed = poseModel(model, pose);
    // Small objects are enlarged, or the camera would be too close to them.
    const points = posed.points.map(point => point.map((v, axis) => (v - target[axis]) * scale)), d = distance * scale;
    renderer.clear(.1, .125, .094);
    renderer.setCamera({ position: [Math.sin(turn) * Math.cos(tilt) * d, -Math.sin(tilt) * d, Math.cos(turn) * Math.cos(tilt) * d], target: [0, 0, 0], focal: 300 });
    renderer.drawModel(model, this.texture, { points, lights: posed.lights });
  },
};

/* ---------- Pictures and sounds ---------- */

function canvasOf({ width, height, pixels }) {
  const canvas = Object.assign(document.createElement('canvas'), { width, height });
  canvas.getContext('2d').putImageData(new ImageData(new Uint8ClampedArray(pixels.buffer), width, height), 0, 0);
  return canvas;
}

function figure(content, caption) {
  const element = document.createElement('figure');
  element.append(content, Object.assign(document.createElement('figcaption'), { textContent: caption }));
  return element;
}

const photo = (jpeg, caption) => figure(Object.assign(new Image(), { src: urlOf(jpeg, 'image/jpeg'), alt: '', loading: 'lazy' }), caption);

const urls = [];
function urlOf(bytes, type) {
  const url = URL.createObjectURL(new Blob([bytes], { type }));
  urls.push(url);
  return url;
}

async function startPictures() {
  const names = [...files.keys()].filter(name => /\.(DAT|TEX|PXL|DBS)$/.test(name)).sort(), select = $('pictureFile');
  for (const name of names) {
    if (/\.(DBS|PXL)$/.test(name)) { select.append(option(name)); continue; }
    if (/^(MAP|ARMOR\d\d)\.DAT$/.test(name) || (await archiveOf(name))?.entries.some(({ type }) => type === 1 || type === 6)) select.append(option(name));
  }
  const open = async () => {
    const name = select.value, bytes = await bytesOf(name);
    let items;
    if (name.endsWith('.DBS')) {
      items = Dino2.parseBackgrounds(bytes).flatMap(({ jpeg, sprites }, i) =>
        [photo(jpeg, `Caméra ${i + 1}`), ...(sprites ? [figure(canvasOf(sprites), `Caméra ${i + 1}, décor ajouté`)] : [])]);
    } else if (name === 'MAP.DAT') {
      items = Dino2.maps(bytes).flatMap((levels, i) => levels.map((level, j) => figure(canvasOf(level), `Plan ${i + 1}${j ? ', étage' : ''}`)));
    } else {
      const list = name.endsWith('.PXL') ? [Dino2.screen(bytes)] : Dino2.pictures(await archiveOf(name));
      items = list.map(image => figure(canvasOf(image), `${image.width} × ${image.height}`));
    }
    if (name === select.value) $('gallery').replaceChildren(...items);
  };
  select.value = files.has('SAVE.DAT') ? 'SAVE.DAT' : names[0];
  select.addEventListener('change', open);
  open();
}

async function startSounds() {
  const select = $('soundFile');
  for (const name of [...files.keys()].sort()) {
    if (name.startsWith('VOIX') || (name.endsWith('.DAT') && (await archiveOf(name))?.entries.some(({ type }) => type === 3 || type === 4))) select.append(option(name));
  }
  const open = async () => {
    const name = select.value;
    const player = (bytes, type, caption) => figure(Object.assign(new Audio(urlOf(bytes, type)), { controls: true }), caption);
    let items;
    if (name.startsWith('VOIX')) items = [player(await bytesOf(name), 'audio/wav', name)];
    else {
      const { entries } = await archiveOf(name);
      items = entries.flatMap(({ type, data }) => type === 4 ? [player(data, 'audio/mpeg', 'Musique')]
        : type === 3 ? Dino2.findSounds(data).map((sound, i) => player(sound, 'audio/wav', `Son ${i + 1}`)) : []);
    }
    if (name === select.value) $('players').replaceChildren(...items);
  };
  select.addEventListener('change', open);
  open();
}

/* ---------- Never seen ---------- */

// The program itself goes to these stages: the beginning, and the two mini-games.
const ENTRANCES = ['ST000', 'ST905', 'ST906'];
// And it shows these cameras when the Giganotosaurus attacks.
const PROGRAM_CAMERAS = { ST402: [39, 40] };

/*
 * Animations that no code of the PC version asks for: file, offset, creature,
 * and the file of the model to move when it is another one.
 */
const REGINA = 'WEP_P000.DAT', DIVER = 'WEP_P20A.DAT';
const UNUSED_ANIMATIONS = [
  ['E00.DAT', 0x11724, 'Vélociraptor'], ['E00.DAT', 0x11cf4, 'Vélociraptor'], ['E00.DAT', 0x17384, 'Vélociraptor'],
  ['E60.DAT', 0xdf7c, 'Allosaure'], ['E60.DAT', 0x10ac8, 'Allosaure'], ['E70.DAT', 0x502c, 'Tricératops'],
  ['E90.DAT', 0x254c, 'Oviraptor'], ['E90.DAT', 0x4dfc, 'Oviraptor'],
  ['E32.DAT', 0x8bcc, 'Cou de plésiosaure'], ['E32.DAT', 0x9eb0, 'Cou de plésiosaure'], ['E32.DAT', 0x122b0, 'Ptéranodon'],
  ['E31.DAT', 0x12f7c, 'Victime, fichier E31', REGINA], ['E31.DAT', 0x15428, 'Victime, fichier E31', REGINA],
  ['E40.DAT', 0x16bac, 'Victime du Giganotosaure', REGINA], ['E90.DAT', 0x19c78, 'Victime de l’oviraptor', REGINA],
  ['E80.DAT', 0x1ad08, 'Victime du mosasaure', DIVER],
];

/** Every preview is drawn by the same hidden canvas, as browsers limit the number of WebGL ones. */
const previews = {
  items: [],

  async start() {
    const hidden = Object.assign(document.createElement('canvas'), { width: 400, height: 300 }), found = new Map();
    this.renderer = new Renderer(hidden);
    for (const [file, offset, name, body = file] of UNUSED_ANIMATIONS) {
      if (!files.has(file) || !files.has(body)) continue;
      if (!found.has(file)) found.set(file, (await archiveOf(file)).entries.filter(({ type }) => type === 5).flatMap(({ data }) => Dino2.findAnimations(data)));
      const animation = found.get(file).find(candidate => candidate.offset === offset);
      const model = animation && (await modelsOf(body)).find(({ bones }) => bones.length === animation.bones);
      if (!model) continue;
      const [skin] = await skinsOf(body, model), canvas = Object.assign(document.createElement('canvas'), { width: 400, height: 300 });
      const item = { animation, model, canvas, texture: this.renderer.texture(skin?.image ?? GREY), date: 0, visible: false };
      this.frame(item);
      this.items.push({ ...item, figure: figure(canvas, `${name}, ${(animation.duration / TICKS).toFixed(1).replace('.', ',')} s`) });
    }
    const observer = new IntersectionObserver(entries => entries.forEach(({ target, isIntersecting }) => {
      this.items.find(({ canvas }) => canvas === target).visible = isIntersecting;
    }));
    this.items.forEach(({ canvas }) => observer.observe(canvas));
    let last = performance.now();
    const loop = now => {
      const ticks = Math.min(6, (now - last) * TICKS / 1000);
      last = now;
      for (const item of this.items) if (item.visible) this.draw(item, ticks);
      requestAnimationFrame(loop);
    };
    requestAnimationFrame(loop);
    return this.items.map(({ figure }) => figure);
  },

  /** Finds a frame that holds the whole animation. */
  frame(item) {
    const { animation, model } = item, used = [...new Set(model.triangles.flat().map(([index]) => index))];
    const low = [Infinity, Infinity, Infinity], high = [-Infinity, -Infinity, -Infinity];
    for (let i = 0; i <= 8; i++) {
      const { points } = poseModel(model, poseAt(animation, animation.duration * i / 8.01));
      for (const index of used) points[index].forEach((v, axis) => { low[axis] = Math.min(low[axis], v); high[axis] = Math.max(high[axis], v); });
    }
    item.center = low.map((v, axis) => (v + high[axis]) / 2);
    item.size = Math.hypot(...low.map((v, axis) => high[axis] - v));
  },

  draw(item, ticks) {
    const { animation, model, center: target, size, canvas } = item, scale = 4000 / size;
    item.date = (item.date + ticks) % animation.duration;
    const { points, lights } = poseModel(model, poseAt(animation, item.date));
    this.renderer.clear(.1, .125, .094);
    this.renderer.setCamera({ position: [4400, -900, 2700], target: [0, 0, 0], focal: 300 });
    this.renderer.drawModel(model, item.texture, { points: points.map(point => point.map((v, axis) => (v - target[axis]) * scale)), lights });
    canvas.getContext('2d').drawImage(this.renderer.canvas, 0, 0);
  },
};

function part(title, explanation, items, className = '') {
  if (!items.length) return [];
  const section = document.createElement('section'), list = Object.assign(document.createElement('div'), { className });
  section.append(Object.assign(document.createElement('h2'), { textContent: title }), Object.assign(document.createElement('p'), { textContent: explanation }), list);
  list.append(...items);
  return [section];
}

/** Writes with the small letters of the game: 13 per line, from the given place of an image. */
function smallLetters(text, letters, { left, top, size }, label = text) {
  const lines = text.split('\n'), width = (Math.max(...lines.map(line => line.trimEnd().length)) + 2) * size, height = (lines.length + 2) * (size + 1);
  const canvas = Object.assign(document.createElement('canvas'), { width, height, className: 'letters' }), context = canvas.getContext('2d');
  context.fillRect(0, 0, width, height);
  lines.forEach((line, y) => [...line].forEach((letter, x) => {
    const index = letter.charCodeAt(0) - 97;
    if (index >= 0 && index < 26) context.drawImage(letters, left + index % 13 * size, top + (index / 13 | 0) * size, size, size, (x + 1) * size, (y + 1) * (size + 1), size, size);
  }));
  canvas.setAttribute('role', 'img');
  canvas.setAttribute('aria-label', label.replace(/\s+/g, ' ').trim());
  return canvas;
}

/** The credit of the navigation screen, with the small letters of the game. */
async function hiddenCredit() {
  const archive = await archiveOf('CORE.DAT');
  if (!archive) return [];
  const letters = canvasOf(new Dino2.VideoMemory().upload(archive).page(8, 0x7dce));
  const canvas = smallLetters('navigation system\n\n\n  programed by\n    gian\n     and\n  capcom all staff\n  thanks', letters, { left: 0, top: 128, size: 8 });
  return [figure(canvas, 'Reconstitué avec la police du jeu, agrandi')];
}

async function startUnseen() {
  const names = [...files.keys()].filter(name => /^ST\w{3}\.DAT$/.test(name) && files.has(name.replace('.DAT', '.DBS'))).map(name => name.slice(0, 5)).sort();
  const stages = new Map(), reached = new Set(ENTRANCES), spoken = new Set();
  for (const name of names) {
    $('unseenStatus').textContent = `Lecture des scripts : ${name}`;
    const block = Dino2.parseArchive(await bytesOf(`${name}.DAT`)).entries.find(({ type, address }) => type === 5 && address === Dino2.STAGE_ADDRESS);
    if (!block) continue;
    const stage = Dino2.parseStage(block.data);
    stages.set(name, stage);
    // A door seldom leads to its own stage.
    stage.script.doors.forEach(to => { const id = to === null ? '' : `ST${to.toString(16).padStart(3, '0').toUpperCase()}`; if (id !== name) reached.add(id); });
    stage.script.voices.forEach(voice => spoken.add(voice));
  }

  const rooms = [], views = [], texts = [];
  for (const [name, stage] of stages) {
    const lost = !reached.has(name), hidden = stage.cameras.flatMap(({ shown }, i) => !shown && !PROGRAM_CAMERAS[name]?.includes(i) ? [i] : []);
    if (lost || hidden.length) {
      const backgrounds = Dino2.parseBackgrounds(await bytesOf(`${name}.DBS`));
      if (lost) rooms.push(...backgrounds.map(({ jpeg }, i) => photo(jpeg, `${name}, caméra ${i + 1}`)));
      else views.push(...hidden.map(i => photo(backgrounds[i].jpeg, `${name}, caméra ${i + 1}`)));
    }
    for (const { text, shown } of stage.script.texts) {
      if (shown || lost) continue;
      const quote = Object.assign(document.createElement('blockquote'), { textContent: text });
      texts.push(figure(quote, name));
    }
  }
  // From 1000, the voices are those of the mini-games, called by the program.
  const voices = [...files.keys()].filter(name => name.startsWith('VOIX')).map(name => +name.slice(5)).filter(id => id < 1000 && !spoken.has(id)).sort((a, b) => a - b);
  const players = [];
  for (const id of voices) {
    const name = `VOIX ${String(id).padStart(4, '0')}`;
    players.push(figure(Object.assign(new Audio(urlOf(await bytesOf(name), 'audio/wav')), { controls: true }), name));
  }

  $('unseenStatus').textContent = 'Recherche des animations';
  const animations = await previews.start(), credit = await hiddenCredit();
  $('unseenStatus').textContent = `${stages.size} lieux analysés.`;
  $('unseenList').replaceChildren(
    ...part('Les salles sans porte', 'Aucune porte du jeu ne mène à ces lieux. Vous pouvez y entrer depuis l’onglet Explorer.', rooms, 'photos'),
    ...part(`${views.length} décors jamais montrés`, 'Ces images appartiennent à des lieux du jeu, mais ni les déplacements ni les scripts ne choisissent leur caméra.', views, 'photos'),
    ...part(`${animations.length} animations jamais lancées`, 'Aucun appel trouvé dans le programme de la version PC. Les animations de victimes sont montrées sur Regina.', animations, 'photos'),
    ...part('Le crédit que personne ne remarque', 'Le jeu l’affiche sur l’écran de navigation du bateau, en gris foncé, avec des lettres de 4 pixels.', credit, 'photos'),
    ...part(`${players.length} répliques jamais dites`, 'Elles ont été enregistrées, et aucun script ne les joue.', players, 'voices'),
    ...part(`${texts.length} textes jamais affichés`, 'Ils sont dans les fichiers du jeu, sans rien pour les faire apparaître.', texts, 'texts'));
}
