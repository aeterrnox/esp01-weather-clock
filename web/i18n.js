// Офлайн-перевод веб-оболочки из пользовательского пакета во Flash часов (/api/lang).
/* exported i18n */
const i18n = (() => {
  const attrs = ['placeholder', 'aria-label', 'title'];
  const originals = new WeakMap();
  let langName = 'Русский', code = 'ru', locale = 'ru-RU', dict = {};
  function t(text, values) {
    let out = typeof dict[text] === 'string' && dict[text] ? dict[text] : text;
    if (values) for (const [k, v] of Object.entries(values)) out = out.split('{' + k + '}').join(v);
    return out;
  }
  function walk(collect) {
    if (typeof document === 'undefined') return [];
    const keys = new Set();
    const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_ELEMENT | NodeFilter.SHOW_TEXT);
    for (let node = walker.nextNode(); node; node = walker.nextNode()) {
      if (node.nodeType === Node.TEXT_NODE) {
        const parent = node.parentElement;
        if (!parent || parent.closest('script, style, [data-i18n-skip]')) continue;
        const orig = originals.get(node) ?? node.data, trimmed = orig.trim();
        if (!trimmed || !/[А-Яа-яЁёA-Za-z]{2}/.test(trimmed)) continue;
        originals.set(node, orig);
        if (collect) keys.add(trimmed);
        else node.data = orig.replace(trimmed, t(trimmed));
      } else {
        const saved = originals.get(node) || {};
        for (const a of attrs) {
          if (!node.hasAttribute(a)) continue;
          saved[a] ??= node.getAttribute(a);
          if (collect) { if (/[А-Яа-яЁёA-Za-z]{2}/.test(saved[a])) keys.add(saved[a]); }
          else node.setAttribute(a, t(saved[a]));
        }
        originals.set(node, saved);
      }
    }
    return [...keys];
  }
  function apply() {
    if (typeof document !== 'undefined') document.documentElement.lang = code;
    walk(false);
  }
  function install(pack) {
    const valid = pack && typeof pack === 'object' && !Array.isArray(pack);
    langName = valid && typeof pack.name === 'string' && pack.name.trim() ? pack.name.trim() : 'Русский';
    code = valid && typeof pack.code === 'string' && /^[a-z]{2,5}$/i.test(pack.code) ? pack.code : 'ru';
    locale = valid && typeof pack.locale === 'string' && /^[a-z]{2,5}(-[A-Z]{2})?$/i.test(pack.locale) ? pack.locale : 'ru-RU';
    dict = {};
    const src = valid && pack.web && typeof pack.web === 'object' ? pack.web : {};
    for (const [k, v] of Object.entries(src)) if (typeof v === 'string') dict[k] = v;
    apply();
  }
  async function load() {
    try {
      const r = await fetch('/api/lang', {cache: 'no-store'});
      if (r.ok) install(await r.json());
    } catch { /* stay on built-in Russian */ }
  }
  return {t, apply, install, load, collect: () => walk(true), name: () => langName, code: () => code, locale: () => locale};
})();
