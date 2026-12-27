'use strict';

const one = selector => document.querySelector(selector);
const all = selector => Array.from(document.querySelectorAll(selector));

// Keep working download links in the static HTML. Only promote an exact,
// stable asset of this repository, even if the API returns other files.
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
        rank(version) < rank(one('[data-version]').textContent) || one('#help').open) return;
    const releases = 'https://github.com/movpushmov/vela/releases';
    function asset(extension) {
      const name = 'Vela-' + version + '-macOS-arm64.' + extension;
      const url = releases + '/download/v' + version + '/' + name;
      return release.assets.some(a => a.name === name && a.browser_download_url === url &&
        a.state === 'uploaded' && Number.isSafeInteger(a.size) && a.size > 0) ? url : null;
    }
    const dmg = asset('dmg');
    const zip = asset('zip');
    if (!dmg && !zip) return;
    all('[data-download], [data-retry]').forEach(a => { a.href = dmg || zip; });
    one('[data-format]').textContent = dmg ? 'DMG' : 'ZIP';
    one('#start').hidden = Boolean(dmg);
    one('#mount').hidden = !dmg;
    if (dmg && zip) {
      all('[data-zip]').forEach(a => { a.href = zip; a.hidden = false; });
      one('.zip').hidden = false;
    }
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
  all('[data-download]').forEach(a => a.addEventListener('click', event => {
    if (event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
    if (help.showModal) help.showModal();
    else location.hash = 'install';
  }));
  help.querySelector('button').onclick = () => help.close();
  help.addEventListener('click', e => {
    const rect = help.getBoundingClientRect();
    if (e.target === help && (e.clientX < rect.left || e.clientX > rect.right ||
                              e.clientY < rect.top || e.clientY > rect.bottom)) help.close();
  });
}

// Moving the divider clips the left shot without resampling either frame.
function comparison() {
  const split = one('.split');
  const slider = one('#compare');
  const before = one('.before');
  const after = one('.after');
  const pictures = all('.shot img');
  const views = all('.zoom button');
  // Reserve the controls before the images arrive. Keep both shots covered
  // until they can be shown together, even on a slow connection.
  split.setAttribute('aria-busy', 'true');
  one('.zoom').hidden = one('#compare-hint').hidden = false;
  function position() {
    const x = slider.valueAsNumber;
    split.style.setProperty('--split', x + '%');
    slider.setAttribute('aria-valuetext', before.textContent + ' ' + x + '%, ' +
      after.textContent + ' ' + (100 - x) + '%');
    // Hide a label before it can cross the divider on small screens.
    const left = split.clientWidth * x / 100;
    before.classList.toggle('covered', left < before.offsetWidth + 32);
    after.classList.toggle('covered', split.clientWidth - left < after.offsetWidth + 32);
  }
  let decoding = false;
  async function ready() {
    if (decoding || !pictures.every(img => img.complete)) return;
    decoding = true;
    try {
      if (pictures.some(img => img.naturalWidth !== 2560 || img.naturalHeight !== 1440)) {
        throw new Error('Unexpected capture size');
      }
      await Promise.all(pictures.map(img => img.decode?.()));
    } catch {
      one('.comparison').hidden = one('.zoom').hidden = true;
      one('.load-error').hidden = false;
      return;
    }
    split.removeAttribute('aria-busy');
    slider.hidden = false;
    views.forEach(button => { button.disabled = false; });
    position();
  }
  views.forEach(button => {
    button.disabled = true;
    button.onclick = () => {
      views.forEach(b => b.setAttribute('aria-pressed', String(b === button)));
      split.dataset.view = button.dataset.view;
    };
  });
  slider.addEventListener('input', position);
  if (window.ResizeObserver) new ResizeObserver(position).observe(split);
  pictures.forEach(img => {
    img.addEventListener('load', ready);
    img.addEventListener('error', ready);
  });
  ready();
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
comparison();
nightSky();
checkRelease();
