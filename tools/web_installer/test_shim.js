// Test only (serve.py --test): stands in for the file dialogs with folders behind the local test server.
(() => {
  const url = (kind, path, query = '') => `/t/${kind}/${path.split('/').map(encodeURIComponent).join('/')}${query}`;
  const post = async (path, query, body) => { const r = await fetch(url('write', path, query), { method: 'POST', headers: { 'X-Test': '1' }, body }); if (!r.ok) throw new Error(`test server ${r.status}`); };
  const list = async (kind, path) => { const r = await fetch(url(kind, path)); return r.ok ? r.json() : null; };
  class Remote {
    constructor(kind, path, start, end) { Object.assign(this, { kind, path, start, end, size: end - start, name: path.split('/').pop() }); }
    slice(a = 0, b = this.size) { return new Remote(this.kind, this.path, this.start + Math.min(a, this.size), this.start + Math.min(b, this.size)); }
    async arrayBuffer() { if (!this.size) return new ArrayBuffer(0); const r = await fetch(url(this.kind, this.path), { headers: { 'X-Range': `${this.start}-${this.end}` } }); return r.arrayBuffer(); }
    stream() { let at = 0; const me = this; return new ReadableStream({ async pull(c) { if (at >= me.size) return c.close(); const n = Math.min(at + (4 << 20), me.size); c.enqueue(new Uint8Array(await me.slice(at, n).arrayBuffer())); at = n; } }, { highWaterMark: 0 }); }
  }
  const missing = () => new DOMException('not found', 'NotFoundError');
  const fileHandle = path => ({ kind: 'file', name: path.split('/').pop(),
    async getFile() { const e = (await list('write', path.split('/').slice(0, -1).join('/'))).find(x => x.name === this.name); if (!e) throw missing(); return new Remote('write', path, 0, e.size); },
    async createWritable() {
      let at = 0, held = [], bytes = 0;
      const temp = path + '.crswap';
      await post(temp, '?at=0');
      const flush = async () => { if (!bytes) return; const body = new Uint8Array(bytes); let n = 0; for (const b of held) { body.set(b, n); n += b.length; } held = []; bytes = 0; await post(temp, `?at=${at}`, body); at += n; };
      return { async write(data) { held.push(data.slice()); bytes += data.byteLength; if (bytes >= 8 << 20) await flush(); }, async close() { await flush(); await post(temp, '?move=' + encodeURIComponent(path.split('/').pop())); }, async abort() { await post(temp, '?delete'); } };
    } });
  const dirHandle = (path, name) => { const at = n => path ? `${path}/${n}` : n; return { kind: 'directory', name,
    async getDirectoryHandle(n, o = {}) { const e = (await list('write', path) || []).find(x => x.name === n && x.dir); if (!e) { if (!o.create) throw missing(); await post(at(n), '?dir'); } return dirHandle(at(n), n); },
    async getFileHandle(n, o = {}) { const e = (await list('write', path) || []).find(x => x.name === n && !x.dir); if (!e && !o.create) throw missing(); return fileHandle(at(n)); },
    async removeEntry(n) { if (!(await list('write', path)).some(x => x.name === n)) throw missing(); await post(at(n), '?delete'); },
    async *entries() { for (const e of await list('write', path)) yield [e.name, { kind: e.dir ? 'directory' : 'file' }]; } }; };
  window.showDirectoryPicker = async () => dirHandle(window.testCard || 'card', window.testCard || 'card');
  window.showSaveFilePicker = async o => fileHandle(o.suggestedName);
  // Puts files of the read folder into one of the page's file inputs, as a dialog would.
  window.testChoose = async (id, folder, filter = () => true) => {
    const out = [];
    const walk = async (path, below) => { for (const e of await list('read', path)) { const p = path ? `${path}/${e.name}` : e.name; if (e.dir) await walk(p, `${below}${e.name}/`); else if (filter(`${below}${e.name}`)) out.push(Object.assign(new Remote('read', p, 0, e.size), { webkitRelativePath: `game/${below}${e.name}` })); } };
    await walk(folder, '');
    const input = document.getElementById(id);
    Object.defineProperty(input, 'files', { value: out, configurable: true });
    input.dispatchEvent(new Event('change'));
    return out.length;
  };
})();
