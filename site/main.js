'use strict';

const one = selector => document.querySelector(selector);
const all = selector => Array.from(document.querySelectorAll(selector));
const pressed = button => button.getAttribute('aria-pressed') === 'true';
const press = (button, value) => button.setAttribute('aria-pressed', String(value));
const toggle = button => press(button, !pressed(button));

// Keep working download links in the static HTML. Only promote an exact,
// newer stable asset of this repository, even if the API returns other files.
async function checkRelease() {
  if (location.protocol !== 'https:') return;
  try {
    const res = await fetch('https://api.github.com/repos/movpushmov/vela/releases/latest', {
      credentials: 'omit', referrerPolicy: 'no-referrer', signal: AbortSignal.timeout(5000),
    });
    if (!res.ok) return;
    const release = await res.json();
    const version = /^v([1-9]\d?\.(?:0|[1-9]\d?)\.(?:0|[1-9]\d?))$/.exec(release.tag_name)?.[1];
    const rank = v => v.split('.').reduce((n, i) => n * 100 + Number(i), 0);
    if (!version || release.draft !== false || release.prerelease !== false ||
        rank(version) <= rank(one('[data-version]').textContent)) return;
    const releases = 'https://github.com/movpushmov/vela/releases';
    const name = 'Vela-' + version + '-macOS-arm64.zip';
    const url = releases + '/download/v' + version + '/' + name;
    if (!release.assets.some(a => a.name === name && a.browser_download_url === url &&
                                a.state === 'uploaded' && a.size > 0)) return;
    all('[data-download], [data-retry]').forEach(a => { a.href = url; });
    all('[data-release]').forEach(a => { a.href = releases + '/tag/v' + version; });
    all('[data-version]').forEach(el => { el.textContent = version; });
  } catch {
    // Offline, rate-limited or unsupported browser. The pinned ZIP remains available.
  }
}

function navigation() {
  const dock = one('.dock');
  const button = one('.menu-button');
  const languages = all('.languages a');
  languages.find(link => link.lang === document.documentElement.lang).setAttribute('aria-current', 'page');
  function menu(open) {
    dock.classList.toggle('expanded', open);
    button.setAttribute('aria-expanded', String(open));
  }
  button.onclick = () => menu(!dock.classList.contains('expanded'));
  document.addEventListener('click', e => {
    if (!button.contains(e.target)) menu(false);
  });
  document.addEventListener('focusin', e => {
    if (!dock.contains(e.target)) menu(false);
  });
  document.addEventListener('keydown', e => {
    if (e.key === 'Escape' && dock.classList.contains('expanded')) {
      menu(false);
      button.focus();
    }
  });
  function updateRoute() {
    languages.forEach(link => { link.hash = location.hash; });
    if (location.hash === '#install') one('#install').open = true;
  }
  updateRoute();
  window.addEventListener('hashchange', updateRoute);
  const links = all('nav a');
  if (window.IntersectionObserver) {
    const tracker = new IntersectionObserver(entries => {
      for (const entry of entries) {
        const link = links.find(a => a.hash === '#' + entry.target.id);
        if (entry.isIntersecting) link.setAttribute('aria-current', 'location');
        else link.removeAttribute('aria-current');
      }
    }, {rootMargin: '-22% 0px -60%'});
    links.forEach(a => tracker.observe(one(a.hash)));
  }
  const help = one('#help');
  function instructions(download) {
    one('.download-note').hidden = !download;
    if (help.showModal) help.showModal();
    else location.hash = 'install';
  }
  all('[data-download]').forEach(a => a.addEventListener('click', event => {
    if (!event.metaKey && !event.ctrlKey && !event.shiftKey && !event.altKey) instructions(true);
  }));
  all('[data-help]').forEach(b => { b.onclick = () => instructions(false); });
  help.querySelector('button').onclick = () => help.close();
  help.addEventListener('click', e => {
    const rect = help.getBoundingClientRect();
    if (e.target === help && (e.clientX < rect.left || e.clientX > rect.right ||
                              e.clientY < rect.top || e.clientY > rect.bottom)) help.close();
  });
}

function library() {
  const sample = one('.window');
  const games = all('.games [data-id]');
  const filters = all('.stores button');
  const query = one('.search input');
  const favorites = one('#favorites');
  const star = one('#star');
  const cap = one('#cap');
  const play = one('#play');
  const stop = one('#stop');
  const panelButtons = all('[data-panel]');
  const starred = new Set();
  const limits = new Map();
  let current = games[0];
  let source = 'all';

  function panel(name) {
    panelButtons.forEach(button => {
      const open = button.dataset.panel === name;
      one('#' + button.dataset.panel).hidden = !open;
      button.setAttribute('aria-expanded', String(open));
    });
  }
  function running(start) {
    sample.classList.toggle('playing', start);
    one('.demo-run').hidden = !start;
    one('.caption span:first-of-type').hidden = start;
    one('.caption span:last-of-type').hidden = !start;
    panel(start ? 'hud' : null);
    (start ? stop : play).focus({preventScroll: true});
  }
  function selectGame(button) {
    panel(null);
    current = button;
    const game = button.dataset.id;
    sample.dataset.game = game;
    games.forEach(b => press(b, b === current));
    const cover = one('#cover');
    const image = button.querySelector('img').src;
    if (cover.src !== image) {
      cover.src = image;
      if (!matchMedia('(prefers-reduced-motion: reduce)').matches) {
        cover.animate?.([{opacity: .72}, {opacity: 1}], {duration: 260, easing: 'ease-out'});
      }
    }
    one('#game').textContent = button.querySelector('span').firstChild.textContent;
    one('.store-tag span').textContent = button.querySelector('small').textContent;
    press(star, starred.has(game));
    cap.value = limits.get(game) || '0';
    one('.fps b').textContent = Math.min(108, Number(cap.value) || 108);
  }
  function filter() {
    const search = query.value.toLowerCase().trim();
    const visible = games.filter(game => {
      game.hidden = (source !== 'all' && game.dataset.store !== source) ||
        (pressed(favorites) && !starred.has(game.dataset.id)) ||
        !game.textContent.toLowerCase().includes(search);
      return !game.hidden;
    });
    filters.forEach(b => press(b, b.dataset.source === source));
    one('#count').textContent = visible.length;
    one('.empty').hidden = one('.no-games').hidden = visible.length !== 0;
    one('.toolbar').hidden = one('.app-actions').hidden = !visible.length;
    if (!visible.length) panel(null);
    else if (current.hidden || !pressed(current)) selectGame(visible[0]);
  }

  games.forEach(b => { b.onclick = () => selectGame(b); });
  query.oninput = filter;
  filters.forEach(button => {
    button.onclick = () => { source = button.dataset.source; filter(); };
  });
  favorites.onclick = () => { toggle(favorites); filter(); };
  star.onclick = () => {
    const id = current.dataset.id;
    if (starred.has(id)) starred.delete(id);
    else starred.add(id);
    press(star, starred.has(id));
    filter();
    if (!one('.empty').hidden) one('#reset-search').focus({preventScroll: true});
  };
  one('#reset-search').onclick = () => {
    source = 'all';
    query.value = '';
    press(favorites, false);
    filter();
    current.focus({preventScroll: true});
  };
  cap.onchange = () => {
    limits.set(current.dataset.id, cap.value);
    one('.fps b').textContent = Math.min(108, Number(cap.value) || 108);
  };
  panelButtons.forEach(button => {
    const name = button.dataset.panel;
    const card = one('#' + name);
    button.onclick = () => {
      const opening = card.hidden;
      panel(opening ? name : null);
      if (opening) card.querySelector('button').focus({preventScroll: true});
    };
    card.querySelector('button').onclick = () => {
      panel(null);
      (sample.classList.contains('playing') ? stop : button).focus({preventScroll: true});
    };
  });
  sample.addEventListener('keydown', e => {
    if (e.key !== 'Escape' || e.target === query || e.target === cap) return;
    if (sample.classList.contains('playing')) running(false);
    else one('.panel:not([hidden]) button')?.click();
  });
  play.onclick = () => running(true);
  stop.onclick = () => running(false);
  // A desktop-only search or favorites filter must not strand a narrow view.
  const compact = matchMedia('(max-width: 700px)');
  compact.addEventListener('change', e => {
    if (e.matches && (query.value || pressed(favorites))) {
      press(favorites, false);
      query.value = '';
      filter();
    }
  });
  selectGame(current);
  filter();
  sample.inert = false;
}

function frames() {
  // Explicit demo data, one sample per second. These are not user measurements.
  const samples = [10,9,11,9,8,9,13,11,10,13,9,8,9,11,14,11,13,8,12,9,
    11,10,13,12,8,11,8,10,14,13,17,11,9,8,12,14,10,12,8,10,12,10,
    17,48,22,11,10,11,10,11,9,12,14,11,8,10,8,11,9,10];
  const index = one('#scrub');
  const x = i => 600 * i / (samples.length - 1);
  const y = i => 160 - 3 * samples[i];
  const path = samples.map((_, i) => (i ? 'L' : 'M') + x(i) + ' ' + y(i)).join('');
  one('.plot .line').setAttribute('d', path);
  one('.plot .area').setAttribute('d', path + ' V160 H0Z');
  function scrub() {
    const i = Number(index.value);
    const time = '00:' + String(i).padStart(2, '0');
    one('#duration').value = samples[i];
    one('#second').textContent = time;
    one('.plot .cursor').setAttribute('d', 'M' + x(i) + ' 0 V160');
    one('.point').style.left = x(i) / 6 + '%';
    one('.point').style.top = y(i) / 1.6 + '%';
    index.setAttribute('aria-valuetext', time + ', ' + samples[i] + ' ms');
  }
  index.oninput = scrub;
  one('#peak').onclick = () => {
    index.value = samples.indexOf(Math.max(...samples));
    scrub();
  };
  scrub();
  const views = all('[data-view]');
  views.forEach(button => {
    button.onclick = () => {
      views.forEach(b => press(b, b === button));
      const report = button.dataset.view === 'report';
      one('#counter').hidden = report;
      one('.trace-card').hidden = !report;
    };
  });
  const speed = one('#speed');
  speed.oninput = () => {
    const game = Number(speed.value);
    const extra = Math.min(144 - game, game);
    one('#real').value = game;
    one('#extra').value = extra;
    one('#total').value = game + extra;
    speed.setAttribute('aria-valuetext', game + ' FPS');
    speed.style.setProperty('--filled', (game - 48) * 100 / 96 + '%');
  };
  speed.oninput();
  all('.key-row, .trace-card, #speed').forEach(el => { el.inert = false; });
}

// The star field is painted once per size. It never follows the pointer.
function nightSky() {
  const canvas = one('#stars');
  const pen = canvas.getContext('2d');
  if (!pen) return;
  function paint() {
    const density = Math.min(2, window.devicePixelRatio || 1);
    const w = canvas.clientWidth;
    const h = canvas.clientHeight;
    canvas.width = Math.round(w * density);
    canvas.height = Math.round(h * density);
    pen.scale(density, density);
    let seed = 1409;
    function rand() {
      seed = Math.imul(seed, 16807) >>> 0;
      return seed / 4294967296;
    }
    for (let i = 0; i < w * h / 820; i++) {
      const x = w * rand(), y = h * rand();
      const depth = rand();
      const fade = Math.min(1, Math.abs(x / w - .5) * 2.4 + .08);
      const r = .2 + .96 * depth ** 6;
      pen.globalAlpha = (.25 + .6 * rand()) * fade;
      pen.fillStyle = rand() < .5 ? '#fcac76' : '#ffecda';
      pen.beginPath();
      pen.arc(x, y, r, 0, Math.PI * 2);
      pen.fill();
      if (depth > .975) {
        const glow = pen.createRadialGradient(x,y,0,x,y,8);
        glow.addColorStop(0, '#ff994d80');
        glow.addColorStop(1, '#ff9a4f00');
        pen.fillStyle = glow;
        pen.fillRect(x - 8, y - 8, 16, 16);
      }
    }
  }
  paint();
  if (window.ResizeObserver) new ResizeObserver(paint).observe(canvas);
}

navigation();
library();
frames();
nightSky();
checkRelease();
