// Import and export of SavedGame.dat on the Start page, against a stub of the Emscripten FS.
import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {exportSavedGame, importSavedGame, savedGameSize} from '../web/web-game-data.mjs';

const directory = '/store/LemmingsWebolution';
const save = directory + '/SavedGame.dat';

function stubFS({failRename = false, failSync = false, failWrite = null} = {}, state = {}) {
  const files = state.files ?? new Map();
  const directories = state.directories ?? new Set(['/store']);
  let clock = 1000;
  const fs = {
    files, directories, syncs: 0,
    analyzePath: path => ({exists: files.has(path) || directories.has(path)}),
    mkdir: path => { directories.add(path); },
    readFile: path => {
      if (!files.has(path)) throw new Error('ENOENT ' + path);
      return Uint8Array.from(files.get(path).bytes);
    },
    writeFile(path, bytes) {
      if (failWrite && path.endsWith(failWrite)) throw new Error('EIO ' + path);
      files.set(path, {bytes: Uint8Array.from(bytes), time: clock++});
    },
    stat: path => ({mtime: new Date(files.get(path).time)}),
    utime(path, time) { files.get(path).time = time; },
    rename(from, to) {
      if (failRename) throw new Error('EBUSY rename');
      files.set(to, files.get(from));
      files.delete(from);
    },
    unlink: path => { files.delete(path); },
    syncfs(populate, callback) {
      assert.equal(populate, false);
      fs.syncs++;
      callback(failSync ? new Error('IndexedDB is full') : null);
    },
  };
  return fs;
}

const image = fill => Uint8Array.from({length: savedGameSize}, (_, index) => (index * 7 + fill) & 0xff);
const never = () => assert.fail('must not ask');

// Wrong size: nothing changes and nothing is asked.
{
  const fs = stubFS();
  for (const size of [0, 1503, 1505]) {
    const result = await importSavedGame(fs, new Uint8Array(size), never);
    assert.equal(result.ok, false);
    assert.equal(result.message, `That file is not a saved game (expected 1504 bytes, got ${size}).`);
  }
  assert.equal(fs.files.size, 0);
  assert.equal(fs.directories.has(directory), false);
  assert.equal(fs.syncs, 0);
}

// First save: no confirmation, byte for byte, no backup, no leftover temporary, synced.
{
  const fs = stubFS();
  assert.equal(exportSavedGame(fs), null);
  const first = image(1);
  first[3] = 0xff; // every field is kept, known or not
  const result = await importSavedGame(fs, first, never);
  assert.deepEqual(result, {ok: true, message: 'Saved game loaded. It is used when you start the game.'});
  assert.deepEqual([...fs.files.keys()], [save]);
  assert.deepEqual(fs.readFile(save), first);
  assert.equal(fs.syncs, 1);
}

// Replace: asks first, keeps exactly one backup, and a declined prompt changes nothing.
{
  const fs = stubFS();
  const [a, b, c] = [image(1), image(2), image(3)];
  await importSavedGame(fs, a, never);
  let asked = 0;
  const declined = await importSavedGame(fs, b, () => { asked++; return false; });
  assert.equal(declined.ok, false);
  assert.equal(asked, 1);
  assert.deepEqual(fs.readFile(save), a);
  assert.equal(fs.files.has(save + '.bak'), false);
  assert.equal(fs.syncs, 1);

  assert.equal((await importSavedGame(fs, b, () => true)).ok, true);
  assert.deepEqual(fs.readFile(save), b);
  assert.deepEqual(fs.readFile(save + '.bak'), a);
  assert.equal((await importSavedGame(fs, c, () => true)).ok, true);
  assert.deepEqual(fs.readFile(save), c);
  assert.deepEqual(fs.readFile(save + '.bak'), b);
  assert.deepEqual([...fs.files.keys()].sort(), [save, save + '.bak']);
  assert.ok(fs.files.get(save).time > fs.files.get(save + '.bak').time - 1);
  assert.equal(fs.syncs, 3);
}

// A rename or temporary-write failure leaves the prior good save intact and no temporary behind.
for (const options of [{failRename: true}, {failWrite: '.tmp'}, {failWrite: '.bak'}]) {
  const fs = stubFS();
  const old = image(9);
  await importSavedGame(fs, old, never);
  fs.files.get(save).time = 5000;
  const failing = stubFS(options, fs);
  const result = await importSavedGame(failing, image(4), () => true);
  assert.equal(result.ok, false, JSON.stringify(options));
  assert.match(result.message, /The stored saved game is unchanged\./);
  assert.deepEqual(fs.readFile(save), old);
  assert.equal(fs.files.has(save + '.tmp'), false);
}

// A storage failure after the rename restores the previous save (or removes the first one).
{
  const fs = stubFS();
  const old = image(5);
  await importSavedGame(fs, old, never);
  const failing = stubFS({failSync: true}, fs);
  const result = await importSavedGame(failing, image(6), () => true);
  assert.equal(result.ok, false);
  assert.match(result.message, /IndexedDB is full/);
  assert.deepEqual(failing.readFile(save), old);
  const empty = stubFS({failSync: true});
  assert.equal((await importSavedGame(empty, image(6), never)).ok, false);
  assert.equal(empty.files.has(save), false);
}

// Export returns the stored bytes unchanged and only reads; export then upload round-trips.
{
  const fs = stubFS();
  const original = image(7);
  await importSavedGame(fs, original, never);
  const before = new Map([...fs.files].map(([path, file]) => [path, {...file}]));
  const exported = exportSavedGame(fs);
  assert.deepEqual(exported, original);
  assert.deepEqual(new Map([...fs.files].map(([path, file]) => [path, {...file}])), before);
  assert.equal(fs.syncs, 1);
  const other = stubFS();
  assert.equal((await importSavedGame(other, exported, never)).ok, true);
  assert.deepEqual(exportSavedGame(other), original);
  fs.files.get(save).bytes = new Uint8Array(10);
  assert.throws(() => exportSavedGame(fs), /not 1504/);
}

// The page wires the controls, keeps them to the Start screen and uses the module functions.
{
  const html = await readFile(new URL('../web/webolution.html', import.meta.url), 'utf8');
  assert.match(html, /<button id="upload-save" type="button" hidden>Upload saved game<\/button>/);
  assert.match(html, /<button id="download-save" type="button" hidden>Download saved game<\/button>/);
  assert.match(html, /<input id="save-input" type="file" accept="\.dat" hidden>/);
  assert.match(html, /#page-actions \{[^}]*flex-direction: column;/);
  assert.match(html, /#upload-save \{[^}]*font-size: \.875rem;/);
  assert.match(html, /#download-save, #change-data \{[^}]*background: none; color: #abe4ff;[^}]*text-decoration: underline;/);
  assert.match(html, /<div id="save-actions">[\s\S]*?<button id="upload-save"[\s\S]*?<button id="download-save"[\s\S]*?<\/div>\s*<hr>\s*<div id="data-actions">[\s\S]*?<button id="change-data"/);
  assert.match(html, /Replace the saved game stored in this browser\?/);
  assert.match(html, /startButton\.hidden = true;\s*changeButton\.hidden = true;\s*uploadSaveButton\.hidden = true;\s*downloadSaveButton\.hidden = true;/);
  assert.match(html, /URL\.revokeObjectURL\(url\)/);
}
console.log('web saved game: ok');
