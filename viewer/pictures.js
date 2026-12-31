'use strict';
/* ---------- Pictures: one long gallery per kind, filled while scrolling ---------- */

const KINDS = [
  { name: 'Décors', test: name => name.endsWith('.DBS'), title: name => `${name.slice(0, 5)}, chapitre ${name[2]}` },
  { name: 'Dinosaures', test: name => /^(E[0-9A]\d|KOF_)/.test(name) },
  { name: 'Personnages et armes', test: name => /^(WEP|WP|M_P|P\d|ARMOR)/.test(name) },
  { name: 'Lieux', test: name => /^(ST\w{3}|DOOR|DEMO)/.test(name) && !name.endsWith('.DBS'), hint: 'Objets et textures posés dans les décors' },
  { name: 'Plans', test: name => /^MAP/.test(name) },
  { name: 'Écrans et menus', test: () => true },
];
const FULL_MAPS = 'MAP.DAT', ARMOUR = /^ARMOR\d\d\.DAT$/;

const pictures = {
  async start() {
    this.files = new Map(KINDS.map(kind => [kind, []]));
    for (const name of [...files.keys()].filter(name => /\.(DAT|TEX|PXL|DBS)$/.test(name)).sort()) {
      if (await this.hasPictures(name)) this.files.get(KINDS.find(kind => kind.test(name))).push(name);
    }
    $('kinds').append(...KINDS.filter(kind => this.files.get(kind).length).map(kind => {
      const button = Object.assign(document.createElement('button'), { textContent: kind.name, title: kind.hint ?? '' });
      button.addEventListener('click', () => this.open(kind));
      kind.button = button;
      return button;
    }));
    this.watcher = new IntersectionObserver(entries => entries.forEach(({ target, isIntersecting }) => isIntersecting ? this.fill(target) : this.empty(target)), { rootMargin: '1200px' });
    $('pictureSearch').addEventListener('input', () => this.list());
    $('pictureSearch').addEventListener('keydown', event => { if (event.key === 'Enter') this.goTo(this.names[0]); });
    const resize = () => $('gallery').style.setProperty('--size', `${$('pictureSize').value}px`);
    $('pictureSize').addEventListener('input', resize);
    resize();
    addEventListener('scroll', () => { this.waiting ??= requestAnimationFrame(() => { this.waiting = null; this.follow(); }); }, { passive: true });
    for (const type of ['wheel', 'touchmove', 'keydown', 'pointerdown']) addEventListener(type, () => { this.target = null; }, { passive: true, capture: true });
    this.startLarge();
    this.open(KINDS.find(kind => this.files.get(kind).length));
  },

  /** Only reads the directory of the file. */
  async hasPictures(name) {
    if (/\.(DBS|PXL)$/.test(name) || name === FULL_MAPS || ARMOUR.test(name)) return true;
    const archive = Dino2.parseArchive(new Uint8Array(await files.get(name).slice(0, 2048).arrayBuffer()));
    return !!archive?.entries.some(({ type }) => type === 1 || type === 6);
  },

  /** The pictures of a file: a caption, and an image or a JPEG. */
  of(name) {
    return remember('pictures ' + name, async () => {
      const bytes = await bytesOf(name);
      if (name.endsWith('.DBS')) {
        return Dino2.parseBackgrounds(bytes).flatMap(({ jpeg, sprites }, camera) =>
          [{ caption: `Caméra ${camera + 1}`, jpeg, camera }, ...(sprites ? [{ caption: `Caméra ${camera + 1}, décor ajouté`, image: sprites, camera }] : [])]);
      }
      if (name === FULL_MAPS) return Dino2.maps(bytes).flatMap((levels, i) => levels.map((image, j) => ({ caption: `Plan ${i + 1}${j ? ', étage' : ''}`, image })));
      const images = name.endsWith('.PXL') ? [Dino2.screen(bytes)] : Dino2.pictures(await archiveOf(name));
      return images.filter(({ pixels }) => pixels.some(pixel => pixel >>> 24)).map(image => ({ caption: `${image.width} × ${image.height}`, image }));
    });
  },

  open(kind) {
    this.kind = kind;
    this.target = null;
    KINDS.forEach(({ button }, i) => button?.setAttribute('aria-pressed', KINDS[i] === kind));
    $('pictureSearch').value = '';
    this.list();
    scrollTo(0, 0);
  },

  titleOf(name) { return this.kind.title?.(name) ?? name; },

  list() {
    const filter = $('pictureSearch').value.trim().toUpperCase();
    this.names = this.files.get(this.kind).filter(name => name.includes(filter));
    $('pictureList').replaceChildren(...this.names.map(name => {
      const row = document.createElement('li'), button = Object.assign(document.createElement('button'), { textContent: name.replace(/\.(DAT|DBS|PXL)$/, '') });
      button.dataset.name = name;
      button.addEventListener('click', () => this.goTo(name));
      row.append(button);
      return row;
    }));
    this.watcher.disconnect();
    $('gallery').classList.toggle('flow', !this.kind.title);
    this.sections = this.names.map(name => {
      const section = document.createElement('section'), body = document.createElement('div');
      section.append(Object.assign(document.createElement('h2'), { textContent: this.titleOf(name) }), body);
      section.className = this.kind.title ? 'views' : 'textures';
      return Object.assign(section, { name, body });
    });
    $('gallery').replaceChildren(...this.sections.length ? this.sections : [Object.assign(document.createElement('p'), { textContent: 'Aucun fichier ne porte ce nom.' })]);
    this.sections.forEach(section => this.watcher.observe(section));
    this.follow();
  },

  /** Changes a section, and keeps in place the first one on the screen, or brings the wanted one to the top. */
  change(section, contents, { width = '', height = '' } = {}) {
    const wanted = this.sections.find(({ name }) => name === this.target);
    const anchor = wanted ?? this.sections.find(candidate => candidate.getBoundingClientRect().bottom > this.top()) ?? section;
    const before = wanted ? this.top() + 8 : anchor.getBoundingClientRect().top;
    section.body.replaceChildren(...contents);
    Object.assign(section.body.style, { minWidth: width, minHeight: height });
    const moved = anchor.getBoundingClientRect().top - before;
    if (moved) scrollBy(0, moved);
    this.follow();
  },

  async fill(section) {
    if (section.filled) return;
    section.filled = true;
    const items = await this.of(section.name);
    if (!section.filled || !section.isConnected) return;
    this.change(section, items.map((item, i) => {
      const button = Object.assign(document.createElement('button'), { className: 'picture', title: 'Agrandir' });
      button.append(figure(this.element(item), item.caption));
      button.addEventListener('click', () => this.enlarge(section.name, i));
      return button;
    }));
  },

  /** Frees the pictures that are far away, but not their place. */
  empty(section) {
    if (!section.filled) return;
    section.filled = false;
    const { offsetWidth, offsetHeight } = section.body;
    section.body.querySelectorAll('img').forEach(({ src }) => URL.revokeObjectURL(src));
    if (section.body.childElementCount) this.change(section, [], { width: this.kind.title ? '' : `${offsetWidth}px`, height: `${offsetHeight}px` });
  },

  element({ jpeg, image }) {
    if (image) return canvasOf(image);
    return Object.assign(new Image(320, 240), { src: URL.createObjectURL(new Blob([jpeg], { type: 'image/jpeg' })), alt: '' });
  },

  top() { return document.querySelector('header').getBoundingClientRect().bottom; },

  goTo(name) {
    const section = this.sections.find(candidate => candidate.name === name);
    if (!section) return;
    // The pictures around it may not be there yet: it stays in place until the reader moves.
    this.target = name;
    scrollBy(0, section.getBoundingClientRect().top - this.top() - 8);
    this.mark(section);
  },

  /** Shows in the list which file is on the screen. */
  follow() {
    if ($('pictures').hidden) return;
    if (this.target) return;
    const line = this.top() + 60;
    if (scrollY && this.current?.isConnected && !this.kind.title && Math.abs(this.current.getBoundingClientRect().top - line) < 60) return;
    const current = scrollY ? this.sections.find(section => section.getBoundingClientRect().bottom > line) : this.sections[0];
    this.mark(current);
  },

  mark(current) {
    if (current === this.current) return;
    this.current = current;
    for (const button of $('pictureList').querySelectorAll('button')) {
      const active = button.dataset.name === current?.name;
      button.classList.toggle('current', active);
      if (!active) continue;
      const list = $('pictureList'), at = button.offsetTop - list.offsetTop;
      if (at < list.scrollTop || at > list.scrollTop + list.clientHeight - 40) list.scrollTop = at - list.clientHeight / 2;
    }
  },

  /* ---------- One picture on the whole screen ---------- */

  startLarge() {
    const dialog = $('large');
    $('largeNext').addEventListener('click', () => this.step(1));
    $('largePrevious').addEventListener('click', () => this.step(-1));
    $('largeClose').addEventListener('click', () => dialog.close());
    $('largeImage').addEventListener('click', () => dialog.close());
    dialog.addEventListener('close', () => this.goTo(this.large.name));
    dialog.addEventListener('keydown', event => {
      const step = { ArrowRight: 1, ArrowDown: 1, ArrowLeft: -1, ArrowUp: -1 }[event.key];
      if (!step) return;
      event.preventDefault();
      this.step(step);
    });
    $('largeExplore').addEventListener('click', async () => {
      const { name, item } = this.large;
      dialog.close();
      show('explore');
      await explorer.visit(name.slice(0, 5), item.camera);
    });
    $('largeSave').addEventListener('click', async () => {
      const { name, index, item } = this.large;
      const blob = item.jpeg ? new Blob([item.jpeg], { type: 'image/jpeg' }) : await new Promise(resolve => canvasOf(item.image).toBlob(resolve));
      const link = Object.assign(document.createElement('a'), { href: URL.createObjectURL(blob), download: `${name.replace(/\W/g, '-')}-${index + 1}.${item.jpeg ? 'jpg' : 'png'}` });
      link.click();
      setTimeout(() => URL.revokeObjectURL(link.href), 1000);
    });
  },

  async enlarge(name, index) {
    const items = await this.of(name), item = items.at(index);
    if (index < 0) index += items.length;
    this.large = { name, index, count: items.length, item };
    $('largeImage').querySelectorAll('img').forEach(({ src }) => URL.revokeObjectURL(src));
    $('largeImage').replaceChildren(this.element(item));
    $('largeCaption').textContent = `${this.titleOf(name)} · ${item.caption} · ${index + 1} sur ${items.length}`;
    $('largeExplore').hidden = item.camera === undefined;
    if (!$('large').open) $('large').showModal();
  },

  /** The next picture, or the first one of the next file. */
  async step(by) {
    if (this.stepping) return;
    this.stepping = true;
    try {
      const { name, index, count } = this.large;
      if (index + by >= 0 && index + by < count) return await this.enlarge(name, index + by);
      for (let at = this.names.indexOf(name) + by; at >= 0 && at < this.names.length; at += by) {
        if ((await this.of(this.names[at])).length) return await this.enlarge(this.names[at], by > 0 ? 0 : -1);
      }
    } finally { this.stepping = false; }
  },
};
