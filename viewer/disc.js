'use strict';
/* ---------- The PlayStation disc ---------- */

let disc = null;
document.querySelectorAll('input.disc').forEach(input => input.addEventListener('change', () => input.files.length && openDisc(input.files[0])));

async function openDisc(file) {
  const status = $('welcome').hidden ? $('discStatus') : $('status');
  try {
    status.textContent = 'Lecture du disque…';
    const opened = await PlayStation.Disc.open(file);
    if (!opened.has('SYS_DEB.BIN') || !opened.has('ST608.DBS')) throw new Error('ce n’est pas Dino Crisis 2');
    disc = opened;
  } catch (error) {
    status.textContent = `Disque illisible : ${error.message}. Choisissez la première piste, le plus gros fichier .bin.`;
    return;
  }
  status.textContent = '';
  // Without the PC files, only the disc can be shown.
  if (!files.size) document.querySelectorAll('#tabs button').forEach(button => { button.hidden = button.dataset.tab !== 'disc'; });
  $('welcome').hidden = true;
  $('tabs').hidden = false;
  started.disc = false;
  show('disc');
}

const latin = bytes => { let text = ''; for (let i = 0; i < bytes.length; i += 8192) text += String.fromCharCode(...bytes.subarray(i, i + 8192)); return text; };
/** The text that starts with some words, up to its end mark. */
const textFrom = (program, words) => { const at = program.indexOf(words); return at < 0 ? null : program.slice(at, program.indexOf('\0', at)); };

// The meaning of the diary, for each group of lines.
const DIARY = [
  [3, 'Cherche l’âme sœur. Si vous connaissez quelqu’un de bien, appelez-moi.'],
  [6, 'Bon, tant bien que mal, Dino aussi approche de la fin. Ça fait plaisir.'],
  [2, 'Quand ce sera bouclé, allons à la mer.'],
  [2, 'Encore un effort. Courage, tout le monde !'],
  [1, 'Et j’écris encore !'],
  [3, 'Il faut que j’aille chez le coiffeur, ça gâche mon beau visage.'],
  [1, 'Qui est-ce qui rigole ?'],
  [2, 'J’ai envie de faire du sport, ça me démange.'],
  [3, 'Ces derniers temps, je prends un peu de ventre. Que faire ?'],
  [2, 'Mon beau visage est fichu. Qui est-ce qui rigole ?'],
];
const MESSAGES = [
  ['item dayo', '« C’est un objet ! Regardez tous. C’est classe, non ? » Présent dans le programme, jamais aperçu à l’écran.'],
  ['sirabetara', '« Si tu l’examines, il se passera peut-être quelque chose de bien. Tant qu’à faire, regarde. » Jamais aperçu à l’écran.'],
  ['sirabetanone', '« Tu l’as examiné ! Que dis-tu de cet éclat ? Pas mal, hein ? C’est du beau travail, non ? » En gris, sur la fiche d’un objet.'],
  ['omedetou', '« Bravo ! Continue comme ça, et amuse-toi encore plus. » En orange, sur la fiche d’un objet.'],
];
const SCREENS = {
  WARNINGF: 'L’avertissement français', WARNINGE: 'L’avertissement anglais',
  WARNINGG: 'En allemand : « Es-tu prêt pour Dino Crisis 2 ? Ils t’attendent déjà. » Pas un mot sur la violence.',
  WARNINGJ: 'En japonais : « Ce jeu contient des scènes violentes et des images choquantes. »',
};
const MOVIES = {
  'PROLOG15.STR': 'Prologue, sous-titré en japonais (en chinois sur PC)', 'E3_15.STR': 'Bande-annonce du salon E3', 'VIRGIN.STR': 'Logo de Virgin Interactive',
  'OPEN_30.STR': 'Introduction', 'DIGEST30.STR': 'Résumé', 'EISEI15.STR': 'Satellite', 'ST402_30.STR': 'Le Giganotosaure', 'ST504_15.STR': 'Lieu ST504',
  'ST80A_30.STR': 'Lieu ST80A', 'END30.STR': 'Fin', 'STAFF_30.STR': 'Générique', 'TITLE15.STR': 'Titre',
};
const door = (stage, name) => [name, [
  [0xb4ad8, 0x000b], ...[0x7530, 0x7530, 0x7530, 0x8ad0, 0x8ad0, 0x8ad0, 0x8ad0, 0x7530].map((value, i) => [0xb4adc + i * 2, value]),
  [0xb4aec, 0x400], [0xb4aee, 0], [0xb4af0, 0], [0xb4af2, 0], [0xb4af4, stage], [0xb4af6, 1], [0xb4af8, 0], [0xb4b00, 0]]];
const CHEATS = [
  ['Objets clés, pour lire les messages', [[0xaef48, 0xfffe], [0xaef4a, 0x03ff]]],
  ['Cinématique à l’entrée des salles, interrupteur des développeurs', [[0xae5c4, 0x4000]]],
  door(0x608, 'Première salle : porte vers l’ascenseur ST608'), door(0x707, 'Première salle : porte vers l’ascenseur ST707'),
];

/** A canvas that plays a movie of the disc, read when it is asked for. */
function movieFigure(name) {
  const canvas = Object.assign(document.createElement('canvas'), { width: 320, height: 240 });
  const button = Object.assign(document.createElement('button'), { textContent: 'Lire' }), box = document.createElement('div');
  box.append(canvas, button);
  box.className = 'movie';
  let film = null, sound = null, request = 0;
  const paint = index => {
    const frame = film.frames[index];
    if (canvas.height !== frame.height) canvas.height = frame.height;
    canvas.getContext('2d').drawImage(canvasOf(PlayStation.decodePicture(frame.data(), frame.width, frame.height)), 0, 0);
  };
  const stop = () => { cancelAnimationFrame(request); sound?.context.close(); sound = null; button.textContent = 'Lire'; };
  const open = async () => { film ??= PlayStation.movie(await disc.readRaw(name)); };
  button.addEventListener('click', async () => {
    if (sound) return stop();
    button.disabled = true;
    await open();
    button.disabled = false;
    button.textContent = 'Arrêter';
    const context = new AudioContext(), { ears, rate } = film.sound, buffer = context.createBuffer(ears.length, ears[0].length, rate), source = context.createBufferSource();
    ears.forEach((values, i) => buffer.copyToChannel(values, i));
    source.buffer = buffer;
    source.connect(context.destination);
    source.start();
    sound = { context };
    let shown = -1;
    const loop = () => {
      // Each second of a movie takes 150 sectors.
      const sector = context.currentTime * 150;
      let index = Math.max(0, shown);
      while (index + 1 < film.frames.length && film.frames[index + 1].sector <= sector) index++;
      if (index !== shown) { shown = index; paint(index); }
      if (index === film.frames.length - 1) return stop();
      request = requestAnimationFrame(loop);
    };
    loop();
  });
  return { element: figure(box, MOVIES[name]), preview: async () => { await open(); paint(film.frames.length >> 1); if (film.frames.length > 1000) film = null; } };
}

function table(rows) {
  const list = Object.assign(document.createElement('dl'), { className: 'diary' });
  for (const [term, meaning] of rows) list.append(Object.assign(document.createElement('dt'), { textContent: term }), Object.assign(document.createElement('dd'), { textContent: meaning }));
  return list;
}

/** The names of the files on the computers of the developers. */
function workNames(bytes) {
  const names = latin(bytes).match(/[A-Z]:\/[\x20-\x7e]+/g), list = Object.assign(document.createElement('textarea'), { readOnly: true, rows: 12, spellcheck: false });
  const search = Object.assign(document.createElement('input'), { type: 'search', placeholder: 'Filtrer, par exemple E22 ou SC48' }), count = document.createElement('p');
  list.setAttribute('aria-label', 'Noms des fichiers'); search.setAttribute('aria-label', 'Filtrer les noms');
  const filter = () => {
    const found = names.filter(name => name.toUpperCase().includes(search.value.toUpperCase()));
    list.value = found.join('\n');
    count.textContent = `${found.length} noms`;
  };
  search.addEventListener('input', filter);
  filter();
  const box = Object.assign(document.createElement('div'), { className: 'names' });
  box.append(search, count, list);
  return { box, count: names.length };
}

async function startDisc() {
  $('discPicker').hidden = !!disc;
  $('discList').replaceChildren();
  if (!disc) { started.disc = false; return; }
  const status = text => { $('discStatus').textContent = text; }, add = (...sections) => $('discList').append(...sections.flat());
  status('Lecture des programmes');
  const program = latin(await disc.read([...disc.files.keys()].find(name => /^SL[EU]S_\d{3}\.\d\d$/.test(name)))), navigation = latin(await disc.read('SUBSCR6.BIN'));
  const letters = canvasOf(new Dino2.VideoMemory().upload(Dino2.parseArchive(await disc.read('CORE.DAT'), 0, true)).page(12, 0x7c8f)), place = { left: 152, top: 0, size: 4 };

  const diary = textFrom(navigation, 'koibito');
  if (diary) {
    const lines = diary.split('\n');
    let at = 0;
    const rows = DIARY.map(([count, meaning]) => [lines.slice(at, at += count).map(line => line.trim()).filter(Boolean).join(' '), meaning]);
    const box = Object.assign(document.createElement('div'), { className: 'split' });
    box.append(smallLetters(diary, letters, place), table(rows));
    add(part('Le journal caché d’un développeur', 'Quand le bateau navigue entre deux zones, ce texte défile trois secondes sur la carte, en lettres de 4 pixels. C’est du japonais écrit en alphabet latin. La version PC ne l’a pas.', [box]));
  }
  add(part('Les mots de l’équipe au joueur', 'Le même procédé, dans le sac. Ces phrases ont aussi disparu de la version PC.',
    MESSAGES.flatMap(([words, meaning]) => { const text = textFrom(program, words); return text ? [figure(smallLetters(text, letters, place), meaning)] : []; }), 'photos'));

  const movies = Object.keys(MOVIES).filter(name => disc.has(name)).map(movieFigure);
  add(part('Les films', 'Le prologue en japonais et la bande-annonce sont sur le disque, mais aucun appel n’a été trouvé pour les lancer.', movies.map(({ element }) => element), 'photos'));

  status('Lecture des images');
  const background = async (name, index, caption) => figure(canvasOf(PlayStation.decodePicture(PlayStation.backgrounds(await disc.read(name))[index], 320, 240)), caption);
  add(part('Le bouton de l’ascenseur abandonné', 'Dans ces deux salles sans porte, un bouton pose une question restée en japonais : « ボタンを押しますか？ » (« Appuyer sur le bouton ? »). La police française l’affiche « ä’œ0 ktkhì ». Oui ou non, rien ne se passe.',
    [await background('ST608.DBS', 0, 'ST608, avec un mannequin gris'), await background('ST608.DBS', 1, 'ST608, le bouton'), await background('ST707.DBS', 0, 'ST707')], 'photos'));
  const screens = [];
  for (const [name, caption] of Object.entries(SCREENS)) if (disc.has(`${name}.PXL`)) screens.push(figure(canvasOf(Dino2.screen(await disc.read(`${name}.PXL`))), caption));
  add(part('Les avertissements', 'Le disque a six langues. Une seule plaisante.', screens, 'photos'));

  const warning = disc.has('LOGO.BIN') && latin(await disc.read('LOGO.BIN')).match(/ *SOFTWARE TERMINATED[\s\S]*?\d{3}-\d{4}/)?.[0].replace(/[^\x20-\x7e]+/g, '\n');
  if (warning) add(part('Le message contre les copies', 'Il attend dans le programme du logo, avec un numéro de téléphone américain, même sur un disque européen.', [Object.assign(document.createElement('pre'), { textContent: warning })]));

  const signs = [];
  for (const name of [...disc.files.keys()].filter(name => /^ST\w{3}\.DAT$/.test(name)).sort()) {
    status(`Lecture des idéogrammes : ${name}`);
    const { entries } = Dino2.parseArchive(await disc.read(name), 0, true), index = entries.findIndex(entry => entry.type === 6 && entry.address === 0xa00240);
    if (index < 0) continue;
    const { bytes } = new Dino2.VideoMemory().upload({ entries: [entries[index]] }), { height } = entries[index], pixels = new Uint32Array(256 * height);
    // 16 greys, 2 dots per byte, at 1152 bytes from the left of the memory and 160 lines from its top.
    for (let y = 0; y < height; y++) for (let x = 0; x < 256; x++) pixels[y * 256 + x] = 0xff000000 | (bytes[(160 + y) * 2048 + 1152 + (x >> 1)] >> (x & 1) * 4 & 15) * 0x111111;
    if (pixels.every(pixel => pixel >>> 0 === 0xff000000)) continue;
    const canvas = Object.assign(canvasOf({ width: 256, height, pixels }), { className: 'letters' });
    signs.push(figure(canvas, name.slice(0, 5)));
  }
  add(part(`Les idéogrammes de ${signs.length} lieux`, 'Le texte est en français, mais chaque lieu garde les signes dont son dialogue japonais avait besoin.', signs, 'photos'));

  const { box, count } = workNames(await disc.read('SYS_DEB.BIN'));
  add(part(`${count} noms de travail`, 'Les chemins des modèles et des animations sur les ordinateurs de l’équipe. E22 y a 27 animations, et aucun modèle.', [box]));
  add(part('Des codes pour voir tout cela en jeu', 'Pour le disque français (SLES-03222), au format GameShark. N’enregistrez pas la partie avec un code actif.',
    CHEATS.map(([name, lines]) => figure(Object.assign(document.createElement('pre'), { textContent: lines.map(([address, value]) => `80${address.toString(16).padStart(6, '0')} ${value.toString(16).padStart(4, '0')}`.toUpperCase()).join('\n') }), name)), 'photos'));

  for (const [i, movie] of movies.entries()) { status(`Aperçu des films : ${i + 1} sur ${movies.length}`); await movie.preview(); }
  status(`${disc.files.size} fichiers sur le disque.`);
}
