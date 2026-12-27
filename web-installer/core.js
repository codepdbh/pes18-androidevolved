// PES18-NX installer: checking the game files, reading mods, writing the ZIP or the SD card. No page code here.
// SPDX-License-Identifier: GPL-3.0-only
import { ZipWriter, crc32Update } from './vendor/ultimate/zip.js';

export const ROOT = 'switch/pes18-nx/';
const BLOCK = 4 * 1024 * 1024;
const hex = bytes => Array.from(bytes, n => n.toString(16).padStart(2, '0')).join('');
const sha256 = async bytes => new Uint8Array(await crypto.subtle.digest('SHA-256', bytes));
export const fmtSize = n => n >= 2 ** 30 ? (n / 2 ** 30).toFixed(2) + ' GB' : (n / 2 ** 20).toFixed(1) + ' MB';

// ---- the player's game ----------------------------------------------------------------------------------------------

// Files from a folder picker: path below the folder that holds default.xex -> File.
export function indexFolder(files) {
  const all = files.map(file => ({ file, path: (file.webkitRelativePath || file.name).replace(/\\/g, '/') }));
  const exe = all.filter(e => /(^|\/)default\.xex$/i.test(e.path)).sort((a, b) => a.path.length - b.path.length)[0];
  if (!exe) throw new Error('No default.xex in this folder. Choose the folder with the extracted disc.');
  const prefix = exe.path.slice(0, -'default.xex'.length);
  const index = new Map();
  for (const e of all) if (e.path.startsWith(prefix)) index.set(e.path.slice(prefix.length).toLowerCase(), e.file);
  return index;
}

export async function fingerprint(file, onBytes = () => {}) {
  const hashes = new Uint8Array(Math.ceil(file.size / BLOCK) * 32);
  for (let at = 0; at < file.size; at += BLOCK) {
    const bytes = await file.slice(at, at + BLOCK).arrayBuffer();
    hashes.set(await sha256(bytes), at / BLOCK * 32);
    onBytes(bytes.byteLength);
  }
  return hex(await sha256(hashes));
}

// The port is made from one exact default.xex; the other files are compared by size here and by content while they are copied.
export async function checkGame(index, game) {
  const missing = game.files.filter(e => !index.has(e.path.toLowerCase())).map(e => e.path);
  if (missing.length) throw new Error(`Missing from your game: ${missing.slice(0, 6).join(', ')}${missing.length > 6 ? ` and ${missing.length - 6} more` : ''}.`);
  const exe = game.files.find(e => e.path === 'default.xex');
  const file = index.get('default.xex');
  if (file.size !== exe.size || await fingerprint(file) !== exe.fingerprint)
    throw new Error('This is another version of the game. PES18-NX needs the European Xbox 360 disc (Title ID 4A3007D3, Media ID 0304E06C), with an unchanged default.xex.');
  const wrong = game.files.filter(e => index.get(e.path.toLowerCase()).size !== e.size).map(e => e.path);
  if (wrong.length) throw new Error(`Changed or damaged: ${wrong.join(', ')}. Use the original files here and add changed files as a mod below.`);
  return game.files.map(e => ({ ...e, path: 'game_root/' + e.path, file: index.get(e.path.toLowerCase()), game: true }));
}

// ---- mods -----------------------------------------------------------------------------------------------------------

async function readZip(file) {
  const view = async (at, length) => new DataView(await file.slice(at, at + length).arrayBuffer());
  const tailAt = Math.max(0, file.size - 65557);
  const tail = await view(tailAt, file.size - tailAt);
  let end = tail.byteLength - 22;
  while (end >= 0 && tail.getUint32(end, true) !== 0x06054b50) end--;
  if (end < 0) throw new Error(`${file.name} is not a complete ZIP file.`);
  let count = tail.getUint16(end + 10, true), size = tail.getUint32(end + 12, true), at = tail.getUint32(end + 16, true);
  if (at === 0xffffffff || count === 0xffff || size === 0xffffffff) {
    const locator = await view(tailAt + end - 20, 20);
    if (locator.getUint32(0, true) !== 0x07064b50) throw new Error(`${file.name}: damaged ZIP file.`);
    const record = await view(Number(locator.getBigUint64(8, true)), 56);
    count = Number(record.getBigUint64(32, true)); size = Number(record.getBigUint64(40, true)); at = Number(record.getBigUint64(48, true));
  }
  if (at + size > file.size) throw new Error(`${file.name}: damaged ZIP file.`);
  const dir = await view(at, size);
  const out = [];
  for (let p = 0, i = 0; i < count; i++) {
    if (p + 46 > size || dir.getUint32(p, true) !== 0x02014b50) throw new Error(`${file.name}: damaged ZIP file.`);
    const names = dir.getUint16(p + 28, true), extras = dir.getUint16(p + 30, true), notes = dir.getUint16(p + 32, true);
    const e = { flags: dir.getUint16(p + 8, true), method: dir.getUint16(p + 10, true), crc: dir.getUint32(p + 16, true),
      packed: dir.getUint32(p + 20, true), size: dir.getUint32(p + 24, true), start: dir.getUint32(p + 42, true),
      name: new TextDecoder().decode(new Uint8Array(dir.buffer, p + 46, names)) };
    for (let x = p + 46 + names, stop = x + extras; x + 4 <= stop;) {
      const id = dir.getUint16(x, true), length = dir.getUint16(x + 2, true);
      if (id === 1) {
        let q = x + 4;
        for (const key of ['size', 'packed', 'start']) if (e[key] === 0xffffffff) { e[key] = Number(dir.getBigUint64(q, true)); q += 8; }
      }
      x += 4 + length;
    }
    p += 46 + names + extras + notes;
    out.push(e);
  }
  return out;
}

// An entry of a ZIP as something with size, slice-free streaming and a check of its contents.
async function zipEntry(file, e) {
  if (e.flags & 1) throw new Error(`${file.name} has a password. Extract it first.`);
  if (e.method !== 0 && e.method !== 8) throw new Error(`${file.name}: ${e.name} uses a compression this page can't read. Extract it first.`);
  const local = new DataView(await file.slice(e.start, e.start + 30).arrayBuffer());
  if (local.getUint32(0, true) !== 0x04034b50) throw new Error(`${file.name}: damaged ZIP file.`);
  const from = e.start + 30 + local.getUint16(26, true) + local.getUint16(28, true);
  const packed = file.slice(from, from + e.packed);
  return { size: e.size, crc: e.crc, stream: () => e.method === 0 ? packed.stream() : packed.stream().pipeThrough(new DecompressionStream('deflate-raw')) };
}

async function firstBytes(source, count) {
  const reader = source.stream().getReader();
  const { value } = await reader.read();
  await reader.cancel();
  return new TextDecoder('latin1').decode((value || new Uint8Array()).subarray(0, count));
}

export const safeName = text => text.replace(/\.(zip|cpk)$/i, '').replace(/[^A-Za-z0-9 _.-]+/g, '').trim().replace(/[ .]+$/, '').replace(/^\.+/, '').slice(0, 40) || 'mod';
const ARCHIVE = /^dt\d\d_(?:[a-z]{3}_)?(?:x36|all)\.cpk$/i;

// One chosen thing (a ZIP, or loose .cpk files) -> { name, files: [{ name, size, source }], notes }.
export async function readMod(name, files, game) {
  const mod = { name: safeName(name), files: [], notes: [] };
  const found = [];
  for (const file of files) {
    if (/\.zip$/i.test(file.name)) {
      for (const e of await readZip(file)) if (/\.cpk$/i.test(e.name)) found.push([e.name.split(/[\\/]/).pop(), await zipEntry(file, e)]);
    } else if (/\.cpk$/i.test(file.name)) found.push([file.name, file]);
    else if (/\.(rar|7z)$/i.test(file.name)) throw new Error(`${file.name}: extract it first, then choose its .cpk files or a ZIP.`);
  }
  if (!found.length) throw new Error(`${name}: no .cpk files in it.`);
  const known = new Set(game.files.map(e => e.path.toLowerCase()));
  for (const [file, source] of found) {
    if (file.startsWith('._')) continue;
    if (mod.files.some(e => e.name.toLowerCase() === file.toLowerCase())) throw new Error(`${name} has ${file} more than once. Extract it and choose the version you want.`);
    if (/_(win|ps[34]?|xb1|xone)\w*\.cpk$/i.test(file)) throw new Error(`${file} is for the PC or PlayStation version. PES18-NX uses Xbox 360 mods (dt..._x36.cpk).`);
    if (await firstBytes(source, 4) !== 'CPK ') throw new Error(`${file} is not a CPK archive, or it is damaged.`);
    if (!known.has(file.toLowerCase()) && !ARCHIVE.test(file)) mod.notes.push(`The game has no file called ${file}, so it may do nothing.`);
    mod.files.push({ name: file, size: source.size, source });
  }
  return mod;
}

// Files that more than one mod brings: [{ file, winner }]. The game reads the folders by name; the last one counts.
export function modConflicts(mods) {
  const seen = new Map(), out = new Map();
  for (const mod of mods) for (const e of mod.files) {
    const key = e.name.toLowerCase();
    if (seen.has(key)) out.set(key, { file: e.name, winner: mod.name });
    seen.set(key, mod);
  }
  return [...out.values()];
}

// taken: folder names already in the SD card's mods folder. A mod with the same name replaces the one there.
export function modEntries(mods, taken = []) {
  const plain = folder => folder.replace(/^\d\d-/, '').toLowerCase();
  let next = 1 + Math.max(0, ...taken.map(t => Number(/^(\d\d)-/.exec(t)?.[1] || 0)));
  return mods.flatMap(mod => {
    const folder = taken.find(t => plain(t) === mod.name.toLowerCase()) || `${String(next++).padStart(2, '0')}-${mod.name}`;
    return mod.files.map(e => ({ path: `mods/${folder}/${e.name}`, size: e.size, file: e.source, mod: folder }));
  });
}

// ---- the port's own files -------------------------------------------------------------------------------------------

// The bytes of a file in one or more downloads, unpacked, in ordinary memory: a Blob this size fails when the browser is short of disk space.
async function download(e, base) {
  const bytes = new Uint8Array(e.size);
  let at = 0;
  const parts = async function* () {
    for (const part of e.parts || [e.path]) {
      const response = await fetch(base + part.split('/').map(encodeURIComponent).join('/'));
      if (!response.ok) throw new Error(`Could not download ${e.path} (${response.status}). Try again in a moment.`);
      const reader = response.body.getReader();
      for (let r; !(r = await reader.read()).done;) yield r.value;
    }
  }();
  let stream = new ReadableStream({ async pull(c) { const { value, done } = await parts.next(); if (done) c.close(); else c.enqueue(value); } });
  if (e.gzip) stream = stream.pipeThrough(new DecompressionStream('gzip'));
  const reader = stream.getReader();
  for (let r; !(r = await reader.read()).done; at += r.value.length) if (at + r.value.length <= e.size) bytes.set(r.value, at);
  return at === e.size && hex(await sha256(bytes)) === e.sha256 ? bytes : null;
}

export async function fetchRelease(manifest, base) {
  const out = [];
  for (const e of manifest.files) {
    let bytes;
    try { bytes = await download(e, base); }
    catch (error) { throw error instanceof TypeError ? new Error(`The download of ${e.path} stopped. Check your connection and try again.`) : error; }
    if (!bytes) throw new Error(`${e.path} did not download correctly. Reload the page and try again.`);
    const stream = () => { let at = 0; return new ReadableStream({ pull(c) { if (at >= bytes.length) return c.close(); c.enqueue(bytes.subarray(at, at += BLOCK)); } }, { highWaterMark: 0 }); };
    out.push({ path: e.path, size: e.size, file: { size: e.size, stream }, release: true });
  }
  return out;
}

// ---- writing --------------------------------------------------------------------------------------------------------

// The bytes of an entry, checked on the way: a game file against the original disc's, a packed mod against its ZIP.
async function* chunks(e, changed, onBytes) {
  if (!e.game) {
    let crc = 0, size = 0;
    const reader = e.file.stream().getReader();
    for (;;) {
      const { value, done } = await reader.read();
      if (done) break;
      if (e.file.crc !== undefined) crc = crc32Update(crc, value);
      size += value.length;
      onBytes(value.length, e.path);
      yield value;
    }
    if (size !== e.size || (e.file.crc !== undefined && crc !== e.file.crc)) throw new Error(`${e.path} is damaged in its ZIP file.`);
    return;
  }
  const hashes = new Uint8Array(Math.ceil(e.size / BLOCK) * 32);
  for (let at = 0; at < e.size; at += BLOCK) {
    const bytes = new Uint8Array(await e.file.slice(at, at + BLOCK).arrayBuffer());
    hashes.set(await sha256(bytes), at / BLOCK * 32);
    onBytes(bytes.length, e.path);
    yield bytes;
  }
  if (hex(await sha256(hashes)) !== e.fingerprint) changed.push(e.path);
}

const damaged = changed => new Error(`Not the original disc's: ${changed.join(', ')}. Extract your disc again, and add changed files as a mod instead.`);

export async function writeZip(sink, entries, onBytes = () => {}) {
  const zip = new ZipWriter(sink), changed = [];
  try {
    for (const e of entries) {
      await zip.addFile(ROOT + e.path, e.size, chunks(e, changed, onBytes));
      if (changed.length) throw damaged(changed);
    }
    return await zip.finish();
  } catch (error) {
    await sink.abort?.(error).catch(() => {});
    throw error;
  }
}

async function folderAt(dir, parts) {
  for (const part of parts) dir = await dir.getDirectoryHandle(part, { create: true });
  return dir;
}

// The SD card's root, its switch folder or the pes18-nx folder itself -> the pes18-nx folder.
export async function portFolder(dir, create) {
  const names = dir.name.toLowerCase() === 'pes18-nx' ? [] : dir.name.toLowerCase() === 'switch' ? ['pes18-nx'] : ['switch', 'pes18-nx'];
  if (create) return folderAt(dir, names);
  try {
    for (const name of names) dir = await dir.getDirectoryHandle(name);
    await dir.getFileHandle('pes18.nro');
    await (await dir.getDirectoryHandle('game_root')).getFileHandle('default.xex');
    return dir;
  } catch { throw new Error('No PES18-NX installation here. Choose the SD card that has it, or use New installation.'); }
}

export async function installedMods(port) {
  const out = [];
  try { for await (const [name, handle] of (await port.getDirectoryHandle('mods')).entries()) if (handle.kind === 'directory') out.push(name); } catch { /* none yet */ }
  return out.sort();
}

// Writes the entries below the port's folder. A game file that is already there and right is left as it is.
export async function writeFolder(port, entries, onBytes = () => {}) {
  let kept = 0;
  const mods = entries.some(e => e.mod) ? await port.getDirectoryHandle('mods', { create: true }) : null;
  for (const folder of new Set(entries.filter(e => e.mod).map(e => e.mod))) await mods.removeEntry(folder, { recursive: true }).catch(() => {});
  for (const e of entries) {
    const parts = e.path.split('/'), name = parts.pop();
    const dir = await folderAt(port, parts);
    if (e.game) {
      const old = await dir.getFileHandle(name).then(h => h.getFile()).catch(() => null);
      if (old && old.size === e.size && await fingerprint(old) === e.fingerprint) { kept++; onBytes(e.size, e.path); continue; }
    }
    const changed = [];
    const out = await (await dir.getFileHandle(name, { create: true })).createWritable();
    try {
      for await (const bytes of chunks(e, changed, onBytes)) await out.write(bytes);
      if (changed.length) throw damaged(changed);
      await out.close();
    } catch (error) { await out.abort().catch(() => {}); throw error; }
  }
  return kept;
}

