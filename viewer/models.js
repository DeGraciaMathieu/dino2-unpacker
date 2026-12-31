'use strict';
/* The models of the game: one card for each shape, then its textures and animations. */

const MODEL_KINDS = ['Dinosaures', 'Personnages', 'Portes et ascenseurs', 'Objets'];
const [DINOSAURS, PEOPLE, DOORS, OBJECTS] = MODEL_KINDS;

/** What the shapes are, by the first file that holds them. The other ones are named after their file. */
const MODEL_NAMES = {
  'E00#0': [DINOSAURS, 'Vélociraptor'], 'E10#0': [DINOSAURS, 'Tyrannosaure'], 'E20#0': [DINOSAURS, 'Ptéranodon'], 'E30#0': [DINOSAURS, 'Plésiosaure'],
  'E31#0': [DINOSAURS, 'Cou de plésiosaure'], 'E40#0': [DINOSAURS, 'Giganotosaure'], 'E50#0': [DINOSAURS, 'Inostrancevia'], 'E60#0': [DINOSAURS, 'Allosaure'],
  'E70#0': [DINOSAURS, 'Tricératops'], 'E80#0': [DINOSAURS, 'Mosasaure'], 'E90#0': [DINOSAURS, 'Oviraptor'], 'EA0#0': [DINOSAURS, 'Compsognathus'],
  'KOF_P11P#0': [DINOSAURS, 'Tyrannosaure, second modèle'], 'ST503#1': [DINOSAURS, 'Giganotosaure, second modèle'], 'ST109#1': [DINOSAURS, 'Ptéranodon au loin'],
  'ST10A#0': [DINOSAURS, 'Libellule'], 'ST10C#1': [DINOSAURS, 'Ptéranodon miniature'],
  'WEP_PT0C#0': [OBJECTS, 'Char'], 'M_TITLE#4': [OBJECTS, 'Char, autre modèle'],
  'WP75A#0': [PEOPLE, 'Gail, arme 05'], 'WP79A#0': [PEOPLE, 'Gail, arme 09'], 'WP83A#0': [PEOPLE, 'Rick, arme 03'], 'WP84A#0': [PEOPLE, 'Rick, arme 04'],
  'SC05#0': [PEOPLE, 'Paula, casque à visière'], 'SC10#2': [PEOPLE, 'Paula casquée'], 'SC10#3': [PEOPLE, 'Paula'], 'SC20#1': [PEOPLE, 'Scaphandre, cinématique'],
  'SC28#2': [PEOPLE, 'David'], 'ST502#2': [PEOPLE, 'Dylan âgé'], 'DOOR00D#0': [DOORS, 'Échelle 00'], 'DOOR02D#0': [DOORS, 'Échelle 02'],
  'DOOR10#0': [DOORS, 'Rideau de fer'], 'DOOR18#0': [DOORS, 'Monte-charge 18'], 'DOOR21#0': [DOORS, 'Trappe 21'], 'DOOR27#0': [DOORS, 'Plateforme 27'],
  'RESULT#0': [OBJECTS, 'Médaille S'], 'RESULT#1': [OBJECTS, 'Médaille A'], 'RESULT#2': [OBJECTS, 'Médaille B'], 'RESULT#3': [OBJECTS, 'Médaille C'], 'RESULT#4': [OBJECTS, 'Médaille D'],
  'ST200#1': [OBJECTS, 'Conteneur'], 'ST903#0': [OBJECTS, 'Conteneur rouge'], 'ST809#2': [OBJECTS, 'Jeep'], 'ST809#3': [OBJECTS, 'Roue de jeep'], 'ST80A#2': [OBJECTS, 'Épave de jeep'],
  'ST10C#5': [OBJECTS, 'Véhicule bâché'], 'ST704#0': [OBJECTS, 'Plateforme à rambardes'], 'ST805#0': [OBJECTS, 'Rocher'], 'ST805#1': [OBJECTS, 'Éboulis'], 'CORE#0': [OBJECTS, 'Hélice'],
};

/** Their texture is not where they say: these ones stay grey. */
const UNREADABLE = ['M_RESULT#0', 'M_RESULT#1', 'ST904#0'];

/** Whether a texture shows something on a model. */
const covers = (image, model) => {
  const texels = model.triangles.flat();
  return texels.filter(([, u, v]) => image.pixels[v * 256 + u] >>> 24).length > texels.length / 10;
};

/** The files to read first: they give its name and its texture to a shape. */
const FILE_ORDER = [/^E\w\w\./, /^KOF/, /^WEP/, /^WP/, /^DOOR/, /^(M_|RES)/, /^SC/, /^ST/, /./];
const SIDE = .9;
const COMMON_TEXTURES = ['CORE.DAT', 'WP00A.DAT', 'WP10A.DAT'];

/** The box around the points in use, in a few poses. */
function boundsOf(model, animation) {
  const used = model.used ??= [...new Set(model.triangles.flat().map(([index]) => index))];
  const low = [Infinity, Infinity, Infinity], high = low.map(value => -value);
  for (let i = 0; i < (animation ? 6 : 1); i++) {
    const pose = animation && poseAt(animation, animation.duration * i / 6), { points } = poseModel(model, pose), at = pose ? pose.root : [0, 0, 0];
    // The camera follows the model on the ground, but not when it jumps.
    for (const index of used) for (const axis of [0, 1, 2]) {
      const value = points[index][axis] - (axis === 1 ? 0 : at[axis]);
      low[axis] = Math.min(low[axis], value);
      high[axis] = Math.max(high[axis], value);
    }
  }
  const half = low.map((value, axis) => (high[axis] - value) / 2), wide = Math.hypot(half[0], half[2]);
  return { center: low.map((value, axis) => (value + high[axis]) / 2), size: Math.max(wide * 1.7, half[1] * 2.5 + wide * .8) || 1 };
}

/** Draws a model in the middle of the screen, whatever its size. */
function portrait(renderer, { model, animation, texture, bounds, date = 0, turn = SIDE, tilt = .2, zoom = 1 }) {
  const pose = animation && poseAt(animation, date % animation.duration), posed = poseModel(model, pose), scale = 4000 / bounds.size, at = pose ? pose.root : [0, 0, 0];
  const points = posed.points.map(point => point.map((value, axis) => (value - bounds.center[axis] - (axis === 1 ? 0 : at[axis])) * scale)), distance = 5000 * zoom;
  renderer.setCamera({ position: [Math.sin(turn) * Math.cos(tilt) * distance, -Math.sin(tilt) * distance, Math.cos(turn) * Math.cos(tilt) * distance], target: [0, 0, 0], focal: 300 });
  renderer.clear(.1, .125, .094);
  renderer.drawModel(model, texture, { points, lights: posed.lights });
}

const models = {
  active: false,
  groups: new Map(),

  async start() {
    this.thumbnails = new Renderer(Object.assign(document.createElement('canvas'), { width: 480, height: 360 }));
    this.renderer = new Renderer($('model'));
    $('modelKinds').replaceChildren(...MODEL_KINDS.map(kind => {
      const button = Object.assign(document.createElement('button'), { textContent: kind });
      button.addEventListener('click', () => { $('modelSearch').value = ''; this.openKind(kind); });
      return button;
    }));
    $('modelSearch').addEventListener('input', () => this.openKind(this.kind));
    $('modelSize').addEventListener('input', () => $('modelGallery').style.setProperty('--size', $('modelSize').value + 'px'));
    $('modelGallery').style.setProperty('--size', $('modelSize').value + 'px');
    this.watcher = new IntersectionObserver(entries => entries.forEach(({ target, isIntersecting }) => {
      target.near = isIntersecting;
      if (isIntersecting) this.paint(target);
    }), { rootMargin: '400px' });
    this.startView();
    this.openKind(DINOSAURS);
    this.loop();
    await this.find();
  },

  /* ---------- Finding them ---------- */

  async find() {
    const rank = name => FILE_ORDER.findIndex(pattern => pattern.test(name));
    const names = [...files.keys()].filter(name => name.endsWith('.DAT')).sort((a, b) => rank(a) - rank(b) || a.localeCompare(b));
    for (const [i, name] of names.entries()) {
      (await modelsOf(name)).forEach((model, index) => this.add(name, index, model));
      $('modelStatus').textContent = `Lecture des fichiers : ${Math.round(i / names.length * 100)} %`;
    }
    $('modelStatus').textContent = '';
    this.complete = true;
    // Some textures are in a file which was read later.
    for (const group of this.groups.values()) if (group.poor && group.card) { group.painted = false; if (group.card.near) this.paint(group.card); }
    if (this.group) this.open(this.group);
  },

  add(name, index, model) {
    // Creatures share their shape between files, with other colours. Two doors with the same shape are two doors.
    const shape = model.vertices.map(({ position, bone }) => [...position, bone]), key = JSON.stringify(model.bones.length > 3 ? shape : [shape, model.triangles]);
    const known = this.groups.get(key);
    if (known) return void known.sources.push({ name, index });
    const base = name.replace('.DAT', ''), id = `${base}#${index}`, [kind, title] = MODEL_NAMES[id] ?? this.guess(base, index);
    const group = { id, kind, title, model, sources: [{ name, index }] };
    this.groups.set(key, group);
    if (kind === this.kind && this.matches(group)) this.show(group);
  },

  guess(base, index) {
    const door = /^DOOR(\w\w)/.exec(base), weapon = /^WEP_P([012])(\w\w)/.exec(base);
    if (door) return [DOORS, `Porte ${door[1]}${index ? ', autre côté' : ''}`];
    if (base === 'M_RESULT') return [OBJECTS, `Trophée, pièce ${index + 1}`];
    if (weapon) return [PEOPLE, `${['Regina', 'Dylan', 'Scaphandre'][weapon[1]]}, arme ${weapon[2]}`];
    return [OBJECTS, `${base}${index ? `, n° ${index + 1}` : ''}`];
  },

  /** The textures of all its files, without the default ones when there are better ones. */
  async skins(group, all) {
    const own = [], common = [], seen = new Set();
    for (const { name, index } of UNREADABLE.includes(group.id) ? [] : group.sources) {
      const model = (await modelsOf(name))[index];
      for (const skin of await skinsOf(name, model)) {
        if (!covers(skin.image, model)) continue;
        let hash = 0;
        for (const pixel of skin.image.pixels) hash = Math.imul(hash, 31) + pixel | 0;
        if (seen.has(hash)) continue;
        seen.add(hash);
        (COMMON_TEXTURES.includes(skin.file) && !textureFiles(name).slice(0, -3).includes(skin.file) ? common : own).push(skin);
      }
      if (own.length && !all) break;
    }
    group.poor = !own.length;
    return own.length ? own : common.length ? common : [{ file: 'sans texture', image: GREY }];
  },

  /** The animations of all its files, each one once. */
  async animations(group) {
    const seen = new Set(), found = [];
    for (const { name, index } of group.sources) {
      for (const animation of (await modelsOf(name))[index].animations) {
        const key = JSON.stringify(animation.poses);
        if (seen.has(key)) continue;
        seen.add(key);
        found.push({ animation, file: name.replace('.DAT', '') });
      }
    }
    return found;
  },

  /* ---------- The cards ---------- */

  matches({ title, sources }) {
    const filter = $('modelSearch').value.trim().toUpperCase();
    return !filter || title.toUpperCase().includes(filter) || sources.some(({ name }) => name.includes(filter));
  },

  openKind(kind) {
    this.kind = kind;
    this.close();
    [...$('modelKinds').children].forEach(button => button.setAttribute('aria-pressed', button.textContent === kind));
    this.watcher.disconnect();
    $('modelGallery').replaceChildren();
    this.shown = [];
    for (const group of this.groups.values()) if (group.kind === kind && this.matches(group)) this.show(group);
    scrollTo(0, 0);
  },

  show(group) {
    if (!group.card) {
      const canvas = Object.assign(document.createElement('canvas'), { width: 480, height: 360 }), count = group.model.animations.length;
      const button = Object.assign(document.createElement('button'), { className: 'card', group, canvas });
      button.append(figure(canvas, group.title), Object.assign(document.createElement('span'), { textContent: count ? `${count} animation${count > 1 ? 's' : ''}` : 'Sans animation' }));
      button.addEventListener('click', () => this.open(group));
      this.liven(button, () => group.preview);
      group.card = button;
    }
    this.shown.push(group);
    $('modelGallery').append(group.card);
    this.watcher.observe(group.card);
  },

  async paint(card) {
    const { group } = card;
    if (group.painted) return;
    group.painted = true;
    const [skin] = await this.skins(group), [animation] = group.model.animations;
    if (group.preview) this.thumbnails.release(group.preview.texture);
    group.preview = { model: group.model, animation, bounds: boundsOf(group.model, animation), texture: this.thumbnails.texture(skin.image), date: 0, turn: SIDE };
    this.draw(card.canvas, group.preview);
  },

  draw(canvas, scene) {
    portrait(this.thumbnails, scene);
    canvas.getContext('2d').drawImage(this.thumbnails.canvas, 0, 0, canvas.width, canvas.height);
  },

  /** Moves a small picture while the pointer is on it. */
  liven(button, scene) {
    button.addEventListener('pointerenter', () => { this.lively = { canvas: button.canvas, scene }; });
    button.addEventListener('pointerleave', () => {
      if (this.lively?.canvas !== button.canvas) return;
      this.lively = null;
      if (scene()) this.draw(button.canvas, Object.assign(scene(), { date: scene().still ?? 0, turn: SIDE }));
    });
  },

  /* ---------- One model ---------- */

  startView() {
    $('modelBack').addEventListener('click', () => this.close());
    $('modelPrevious').addEventListener('click', () => this.step(-1));
    $('modelNext').addEventListener('click', () => this.step(1));
    $('modelPlay').addEventListener('click', () => this.play(!this.playing));
    $('modelTime').addEventListener('input', () => { this.play(false); this.view.date = $('modelTime').value * this.view.animation.duration; });
    $('modelSave').addEventListener('click', () => $('model').toBlob(blob => {
      Object.assign(document.createElement('a'), { href: urlOf(blob, 'image/png'), download: `${this.group.title}.png` }).click();
    }));
    const canvas = $('model');
    canvas.addEventListener('pointerdown', event => canvas.setPointerCapture(event.pointerId));
    canvas.addEventListener('pointermove', event => {
      if (!event.buttons || !this.view) return;
      this.view.turn -= event.movementX * .01;
      this.view.tilt = Math.max(-1.4, Math.min(1.4, this.view.tilt + event.movementY * .01));
    });
    canvas.addEventListener('wheel', event => {
      event.preventDefault();
      if (this.view) this.view.zoom = Math.max(.2, Math.min(3, this.view.zoom * Math.exp(event.deltaY * .001)));
    }, { passive: false });
    addEventListener('keydown', event => {
      if (!this.active || !this.group || /^(INPUT|SELECT)$/.test(event.target.tagName) && event.target.type !== 'checkbox') return;
      const action = {
        ArrowLeft: () => this.step(-1), ArrowRight: () => this.step(1), ArrowUp: () => this.choose(this.chosen - 1), ArrowDown: () => this.choose(this.chosen + 1),
        Escape: () => this.close(), ' ': () => event.target.tagName !== 'BUTTON' && event.target.type !== 'checkbox' && this.play(!this.playing),
      }[event.key];
      if (!action || action() === false) return;
      event.preventDefault();
    });
  },

  async open(group) {
    const token = this.token = Symbol(group.title);
    if (!this.group) this.scroll = scrollY;
    const again = this.group === group;
    this.group = group;
    const [skins, moves] = [await this.skins(group, true), await this.animations(group)];
    if (token !== this.token) return;
    const { model } = group, position = this.shown.indexOf(group);
    $('modelGallery').hidden = true;
    $('modelView').hidden = false;
    $('modelTitle').textContent = group.title;
    $('modelPosition').textContent = `${position + 1} sur ${this.shown.length}`;
    const names = [...new Set(group.sources.map(({ name }) => name.replace('.DAT', '')))];
    $('modelInfo').textContent = `${model.triangles.length} faces, ${model.bones.length} os. ${names.length > 1 ? `Présent dans ${names.length} fichiers` : 'Fichier'} : ${names.join(', ')}.`;
    for (const texture of this.textures ?? []) this.renderer.release(texture);
    this.textures = skins.map(({ image }) => this.renderer.texture(image));
    if (this.small) this.thumbnails.release(this.small);
    this.small = this.thumbnails.texture(skins[0].image);
    this.view = { model, texture: this.textures[0], turn: SIDE, tilt: .2, zoom: 1, ...again && { turn: this.view.turn, tilt: this.view.tilt, zoom: this.view.zoom } };
    $('modelSkins').hidden = skins.length < 2;
    $('modelSkinList').replaceChildren(...skins.map(({ file, image }, i) => {
      const button = Object.assign(document.createElement('button'), { title: file }), canvas = Object.assign(document.createElement('canvas'), { width: 200, height: 150 });
      const texture = this.thumbnails.texture(image), [animation] = model.animations;
      this.draw(canvas, { model, animation, texture, bounds: boundsOf(model, animation), turn: SIDE });
      this.thumbnails.release(texture);
      button.append(canvas);
      button.addEventListener('click', () => this.dress(i, image));
      return button;
    }));
    this.moves = moves;
    $('modelMoves').hidden = $('modelPlayer').hidden = !moves.length;
    $('modelMoveCount').textContent = `${moves.length} animation${moves.length > 1 ? 's' : ''}`;
    this.moveWatcher?.disconnect();
    this.moveWatcher = new IntersectionObserver(entries => entries.forEach(({ target, isIntersecting }) => isIntersecting && this.paintMove(target)), { rootMargin: '200px' });
    let file, number = 0;
    $('modelMoveList').replaceChildren(...moves.flatMap((move, i) => {
      const heading = move.file !== file && new Set(moves.map(other => other.file)).size > 1 ? [Object.assign(document.createElement('h4'), { textContent: move.file })] : [];
      if (move.file !== file) { file = move.file; number = 0; }
      const canvas = Object.assign(document.createElement('canvas'), { width: 200, height: 150 }), button = Object.assign(document.createElement('button'), { canvas, move });
      button.append(figure(canvas, `${++number} · ${(move.animation.duration / TICKS).toFixed(1).replace('.', ',')} s`));
      button.addEventListener('click', () => this.choose(i));
      this.liven(button, () => move.scene);
      this.moveWatcher.observe(button);
      return [...heading, button];
    }));
    this.buttons = [...$('modelMoveList').querySelectorAll('button')];
    this.dress(0);
    if (moves.length) this.choose(0);
    else this.view.bounds = boundsOf(model);
    this.play(true);
    if (!again) { $('modelMoveList').scrollTop = 0; scrollTo(0, 0); }
  },

  paintMove(button) {
    const { move, canvas } = button, { animation } = move;
    move.scene ??= { model: this.group.model, animation, bounds: boundsOf(this.group.model, animation), still: animation.duration * .4, turn: SIDE };
    Object.assign(move.scene, { texture: this.small, date: move.scene.still });
    this.draw(canvas, move.scene);
  },

  dress(index, image) {
    this.view.texture = this.textures[index];
    [...$('modelSkinList').children].forEach((button, i) => button.setAttribute('aria-pressed', i === index));
    if (!image) return;
    this.thumbnails.release(this.small);
    this.small = this.thumbnails.texture(image);
    for (const button of this.buttons) if (button.move.scene) this.paintMove(button);
  },

  choose(index) {
    const move = this.moves[index];
    if (!move) return;
    this.chosen = index;
    Object.assign(this.view, { animation: move.animation, bounds: boundsOf(this.group.model, move.animation), date: 0 });
    this.buttons.forEach((button, i) => button.setAttribute('aria-pressed', i === index));
    const list = $('modelMoveList'), button = this.buttons[index], top = button.offsetTop - list.offsetTop;
    if (top < list.scrollTop || top + button.offsetHeight > list.scrollTop + list.clientHeight) list.scrollTop = top - list.clientHeight / 2 + button.offsetHeight / 2;
    this.play(true);
  },

  play(playing) {
    this.playing = playing;
    $('modelPlay').textContent = playing ? 'Pause' : 'Lecture';
  },

  step(by) {
    const count = this.shown.length, at = this.shown.indexOf(this.group);
    if (count) this.open(this.shown[(at + by + count) % count]);
  },

  close() {
    this.token = null;
    if ($('modelView').hidden) return;
    const { card } = this.group;
    this.group = this.view = null;
    $('modelView').hidden = true;
    $('modelGallery').hidden = false;
    scrollTo(0, this.scroll);
    card.scrollIntoView({ block: 'nearest' });
    card.focus({ preventScroll: true });
  },

  loop() {
    let last = performance.now();
    const loop = now => {
      const ticks = Math.min(6, (now - last) * TICKS / 1000);
      last = now;
      requestAnimationFrame(loop);
      if (!this.active) return;
      const scene = this.lively?.scene();
      if (scene) {
        scene.date = (scene.date ?? 0) + ticks;
        if (!this.group) scene.turn += ticks * .02;
        this.draw(this.lively.canvas, scene);
      }
      const { view } = this;
      if (!view?.bounds) return;
      if (view.animation && this.playing) {
        view.date += ticks * $('modelSpeed').value;
        if (view.date >= view.animation.duration) {
          view.date %= view.animation.duration;
          if ($('modelChain').checked && this.moves.length > 1) this.choose((this.chosen + 1) % this.moves.length);
        }
        $('modelTime').value = view.date / view.animation.duration;
      }
      portrait(this.renderer, view);
    };
    requestAnimationFrame(loop);
  },
};
