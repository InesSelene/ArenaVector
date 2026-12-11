// localStorage con try/catch (modo privado, APK, etc.)
const mem = {};
export const Storage = {
  get(key, def = null) {
    try {
      const v = localStorage.getItem('av3-' + key);
      return v === null ? (key in mem ? mem[key] : def) : JSON.parse(v);
    } catch (e) {
      return key in mem ? mem[key] : def;
    }
  },
  set(key, val) {
    mem[key] = val;
    try { localStorage.setItem('av3-' + key, JSON.stringify(val)); } catch (e) { /* sin almacenamiento */ }
  },
  remove(key) {
    delete mem[key];
    try { localStorage.removeItem('av3-' + key); } catch (e) { /* nada */ }
  },
};
