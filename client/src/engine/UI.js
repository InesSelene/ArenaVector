// Ayudas de DOM: selección de nodos, pantallas y avisos.
export const $ = (id) => document.getElementById(id);
export const esc = (s) => String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));

export function h(tag, attrs = {}, ...kids) {
  const e = document.createElement(tag);
  for (const k in attrs) {
    const v = attrs[k];
    if (v === false || v == null) continue;
    if (k === 'class') e.className = v;
    else if (k === 'style') e.style.cssText = v;
    else if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
    else e.setAttribute(k, v === true ? '' : v);
  }
  for (const c of kids.flat()) if (c != null && c !== false) e.append(c.nodeType ? c : document.createTextNode(c));
  return e;
}

export const UI = {
  current: null,
  screens: {},
  register(name, el) { this.screens[name] = el; el.classList.add('screen'); el.hidden = true; },
  show(name) {
    for (const k in this.screens) this.screens[k].hidden = k !== name;
    this.current = name;
    document.body.dataset.screen = name || '';
  },
  hideAll() { this.show(null); },
  toast(msg, ms = 2600) {
    let box = $('toasts');
    if (!box) { box = h('div', { id: 'toasts', 'aria-live': 'polite' }); document.body.append(box); }
    const t = h('div', { class: 'toast' }, msg);
    box.append(t);
    setTimeout(() => t.remove(), ms);
    while (box.children.length > 3) box.firstChild.remove();
  },
};
