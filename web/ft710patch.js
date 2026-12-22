// FT-710 web patcher core (LANE-WEB, 18 Dec 2026): pure functions, no DOM, no network. Browsers and Node >= 18.
// Applies OUR bytes (patch_data.js, made by src/display/gen_patch.py) to the user's own copies of Yaesu's official
// SFL files. Every step is md5-checked; the output must equal the released files byte for byte, so a bug here can only
// cause a refusal, never a different file.
'use strict';
const TABLE = Uint8Array.from([30,39,27,18,17,22,25,23,36,37,41,28,13,11,6,4,3,1,2,5,7,12,14,15,24,29,32,34,42,43,8,9,10,16,19,20,21,26,31,33,40,35,38]); // 43
const HDR = 0x240, MAIN_BASE = 0xFFF80000, MAIN_SIZE = 0x80000;

// --- cipher: one stream from key phase 0 (DISPLAY: raw image; MAIN: the S-record text) ---
function sflDecode(src) { const o = new Uint8Array(src.length); for (let i = 0, k = 0; i < src.length; i++) { o[i] = (src[i] - TABLE[k]) & 255; if (++k === 43) k = 0; } return o; }
function sflEncode(src) { const o = new Uint8Array(src.length); for (let i = 0, k = 0; i < src.length; i++) { o[i] = (src[i] + TABLE[k]) & 255; if (++k === 43) k = 0; } return o; }

// --- CRC-32 (zlib/ZIP) and the SFL CRC = crc32(payload || A6 EC 9E 13) ---
const CRC_T = (() => { const t = new Uint32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; } return t; })();
function crc32(buf, crc = 0) { crc = ~crc >>> 0; for (let i = 0; i < buf.length; i++) crc = CRC_T[(crc ^ buf[i]) & 255] ^ (crc >>> 8); return ~crc >>> 0; }
function sflCrc(payload) { return crc32(Uint8Array.of(0xA6, 0xEC, 0x9E, 0x13), crc32(payload)); }

// --- header: keep Yaesu's 9 x 64-byte header from the USER's file, rewrite line 8 (tag, total length, CRC) ---
const latin1 = (u8) => { let s = ''; for (let i = 0; i < u8.length; i += 0x8000) s += String.fromCharCode.apply(null, u8.subarray(i, i + 0x8000)); return s; };
const toBytes = (s) => { const o = new Uint8Array(s.length); for (let i = 0; i < s.length; i++) o[i] = s.charCodeAt(i); return o; };
function sflSeal(stockFile, payload) {
  const kind = latin1(stockFile.subarray(8 * 64, 9 * 64)).trim().split(/\s+/)[0];          // "PC" or "MC"
  const crc = sflCrc(payload).toString(16).toUpperCase().padStart(8, '0');
  const line = (kind.padEnd(16) + String(HDR + payload.length).padEnd(16) + crc).padEnd(62) + '\r\n';
  const out = new Uint8Array(HDR + payload.length);
  out.set(stockFile.subarray(0, HDR)); out.set(toBytes(line), 8 * 64); out.set(payload, HDR); return out;
}

// --- MAIN S-records ---
const AL = { S1: 2, S2: 3, S3: 4 };
function srecParse(l) {                       // -> {t, addr, data, al} or null (S0/S7/blank)
  const t = l.slice(0, 2), al = AL[t]; if (!al) return null;
  const n = parseInt(l.slice(2, 4), 16), addr = parseInt(l.slice(4, 4 + 2 * al), 16);
  const data = new Uint8Array(n - al - 1); for (let i = 0; i < data.length; i++) data[i] = parseInt(l.substr(4 + 2 * al + 2 * i, 2), 16);
  return { t, addr, data, al };
}
const hx = (v, w) => v.toString(16).toUpperCase().padStart(w, '0');
function srecFormat(r) {
  const n = r.al + r.data.length + 1; let sum = n, s = r.t + hx(n, 2);
  for (let i = r.al - 1; i >= 0; i--) { const b = Math.floor(r.addr / 2 ** (8 * i)) & 255; sum += b; s += hx(b, 2); }
  for (const b of r.data) { sum += b; s += hx(b, 2); }
  return s + hx(~sum & 255, 2);
}
function mainImage(text) {                    // decoded S-record text (string) -> 512 KB image, 0xFF fill
  const img = new Uint8Array(MAIN_SIZE).fill(0xFF);
  for (const l of text.split('\r\n')) { const r = srecParse(l); if (r && r.addr >= MAIN_BASE) img.set(r.data, r.addr - MAIN_BASE); }
  return img;
}
function packMain(stockFile, newImg) {        // = pack_sa.pack_main
  const lines = latin1(sflDecode(stockFile.subarray(HDR))).split('\r\n');
  const recs = lines.map(srecParse);
  const covLine = new Int32Array(MAIN_SIZE).fill(-1), covK = new Uint8Array(MAIN_SIZE);
  recs.forEach((r, li) => { if (r && r.addr >= MAIN_BASE) for (let k = 0; k < r.data.length; k++) { covLine[r.addr - MAIN_BASE + k] = li; covK[r.addr - MAIN_BASE + k] = k; } });
  const base = mainImage(lines.join('\r\n')), changed = new Set(), rows = new Set();
  for (let i = 0; i < MAIN_SIZE; i++) if (base[i] !== newImg[i]) {
    if (covLine[i] >= 0) { recs[covLine[i]].data[covK[i]] = newImg[i]; changed.add(covLine[i]); }
    else rows.add(i & ~0xF);
  }
  for (const li of changed) lines[li] = srecFormat(recs[li]);
  for (const r0 of [...rows].sort((a, b) => a - b)) {
    for (let k = 0; k < 16; k++) if (covLine[r0 + k] >= 0) throw new Error('new row overlaps a stock record at ' + hx(MAIN_BASE + r0, 8));
    const pos = recs.findIndex((r) => r && r.addr > MAIN_BASE + r0); if (pos < 0) throw new Error('no record after new row');
    const row = { t: 'S3', addr: MAIN_BASE + r0, data: newImg.slice(r0, r0 + 16), al: 4 };
    lines.splice(pos, 0, srecFormat(row)); recs.splice(pos, 0, row);
  }
  return sflSeal(stockFile, sflEncode(toBytes(lines.join('\r\n'))));
}
function packDisplay(stockFile, newImg) { return sflSeal(stockFile, sflEncode(newImg)); }

// --- patch list: deflate-raw(base64) stream of [varint gap][varint len][len bytes] ---
async function inflateRaw(b64) {
  const z = Uint8Array.from(atob(b64), (c) => c.charCodeAt(0));
  return new Uint8Array(await new Response(new Blob([z]).stream().pipeThrough(new DecompressionStream('deflate-raw'))).arrayBuffer());
}
function applyHunks(img, stream) {            // img: Uint8Array already sized; returns number of bytes written
  let p = 0, at = 0, n = 0;
  const vi = () => { let v = 0, s = 0, b; do { b = stream[p++]; v += (b & 127) * 2 ** s; s += 7; } while (b & 128); return v; };
  while (p < stream.length) { at += vi(); const len = vi(); if (at + len > img.length) throw new Error('hunk out of range');
    img.set(stream.subarray(p, p + len), at); p += len; at += len; n += len; }
  return n;
}
async function sha256hex(u8) { const h = await crypto.subtle.digest('SHA-256', u8); return [...new Uint8Array(h)].map((b) => hx(b, 2)).join('').toLowerCase(); }

// --- MD5 (WebCrypto has none): RFC 1321, compact ---
function md5hex(u8) {
  const K = new Int32Array(64), S = [7,12,17,22,5,9,14,20,4,11,16,23,6,10,15,21];
  for (let i = 0; i < 64; i++) K[i] = Math.floor(Math.abs(Math.sin(i + 1)) * 2 ** 32) | 0;
  const n = ((u8.length + 8) >>> 6) + 1, M = new Int32Array(n * 16), b = new Uint8Array(M.buffer);
  b.set(u8); b[u8.length] = 0x80; const bits = u8.length * 8;
  M[n * 16 - 2] = bits | 0; M[n * 16 - 1] = Math.floor(bits / 2 ** 32) | 0;   // little-endian host (all browsers)
  let a0 = 0x67452301, b0 = 0xefcdab89 | 0, c0 = 0x98badcfe | 0, d0 = 0x10325476;
  for (let o = 0; o < M.length; o += 16) {
    let A = a0, B = b0, C = c0, D = d0;
    for (let i = 0; i < 64; i++) {
      let F, g;
      if (i < 16) { F = (B & C) | (~B & D); g = i; } else if (i < 32) { F = (D & B) | (~D & C); g = (5 * i + 1) & 15; }
      else if (i < 48) { F = B ^ C ^ D; g = (3 * i + 5) & 15; } else { F = C ^ (B | ~D); g = (7 * i) & 15; }
      const s = S[(i >> 4) * 4 + (i & 3)], x = (A + F + K[i] + M[o + g]) | 0;
      A = D; D = C; C = B; B = (B + ((x << s) | (x >>> (32 - s)))) | 0;
    }
    a0 = (a0 + A) | 0; b0 = (b0 + B) | 0; c0 = (c0 + C) | 0; d0 = (d0 + D) | 0;
  }
  return [a0, b0, c0, d0].map((v) => [0, 8, 16, 24].map((s) => hx((v >>> s) & 255, 2)).join('')).join('').toLowerCase();
}

// --- whole flow for one target; opts = list of enabled optional patch sets (e.g. tx_range) ---
async function buildTarget(man, kind, stockFile, optional = []) {
  const T = man.targets[kind];
  if (md5hex(stockFile) !== T.in_md5) throw new Error(kind + ': not Yaesu\'s official file (md5 ' + md5hex(stockFile) + ')');
  const stockImg = kind === 'MAIN' ? mainImage(latin1(sflDecode(stockFile.subarray(HDR)))) : sflDecode(stockFile.subarray(HDR));
  if (md5hex(stockImg) !== T.stock_img_md5) throw new Error(kind + ': decoded stock image mismatch (decoder bug)');
  const img = new Uint8Array(T.new_img_len); img.set(stockImg.subarray(0, Math.min(stockImg.length, img.length)));
  applyHunks(img, await inflateRaw(T.hunks_b64));
  let wantImg = T.new_img_md5, wantOut = T.out_md5;
  if (optional.length > 1) throw new Error('only one optional patch set at a time is supported');   // combos need their own md5s
  for (const o of optional) { const t = o.targets[kind]; if (!t) continue;
    applyHunks(img, await inflateRaw(t.hunks_b64)); wantImg = t.new_img_md5; wantOut = t.out_md5; }
  if (md5hex(img) !== wantImg) throw new Error(kind + ': patched image mismatch');
  const out = kind === 'MAIN' ? packMain(stockFile, img) : packDisplay(stockFile, img);
  const back = kind === 'MAIN' ? mainImage(latin1(sflDecode(out.subarray(HDR)))) : sflDecode(out.subarray(HDR));   // re-decode check
  if (md5hex(back) !== wantImg) throw new Error(kind + ': re-decode of the output differs');
  if (md5hex(out) !== wantOut) throw new Error(kind + ': output md5 differs from the release (' + md5hex(out) + ')');
  return out;
}

const ZIP_DATE = ((2026 - 1980) << 9) | (12 << 5) | 18;   // DOS date 2026-12-18, time 00:00 (fixed: deterministic ZIP)
// --- store-only ZIP (no compression), names e.g. 'FT-710/FT-710_MAIN_V0112.SFL' ---
function zipStore(files) {                    // files: [{name, data:Uint8Array}] -> Uint8Array
  const parts = [], central = []; let off = 0; const enc = (s) => toBytes(s);
  for (const f of files) {
    const nm = enc(f.name), c = crc32(f.data), h = new DataView(new ArrayBuffer(30));
    h.setUint32(0, 0x04034b50, true); h.setUint16(4, 10, true); h.setUint16(10, 0, true); h.setUint16(12, ZIP_DATE, true);
    h.setUint32(14, c, true); h.setUint32(18, f.data.length, true); h.setUint32(22, f.data.length, true); h.setUint16(26, nm.length, true);
    const cd = new DataView(new ArrayBuffer(46));
    cd.setUint32(0, 0x02014b50, true); cd.setUint16(4, 20, true); cd.setUint16(6, 10, true); cd.setUint16(14, ZIP_DATE, true);
    cd.setUint32(16, c, true); cd.setUint32(20, f.data.length, true); cd.setUint32(24, f.data.length, true); cd.setUint16(28, nm.length, true); cd.setUint32(42, off, true);
    parts.push(new Uint8Array(h.buffer), nm, f.data); central.push(new Uint8Array(cd.buffer), nm); off += 30 + nm.length + f.data.length;
  }
  const cdLen = central.reduce((s, p) => s + p.length, 0), e = new DataView(new ArrayBuffer(22));
  e.setUint32(0, 0x06054b50, true); e.setUint16(8, files.length, true); e.setUint16(10, files.length, true); e.setUint32(12, cdLen, true); e.setUint32(16, off, true);
  const all = [...parts, ...central, new Uint8Array(e.buffer)], out = new Uint8Array(all.reduce((s, p) => s + p.length, 0));
  let p = 0; for (const a of all) { out.set(a, p); p += a.length; } return out;
}
// --- feature test: DecompressionStream('deflate-raw') = Chrome/Edge 103+, Firefox 113+, Safari 16.4+ ---
function canInflate() { try { new DecompressionStream('deflate-raw'); return true; } catch (e) { return false; } }
// --- which target is this file? identified by md5 only (never by name) ---
function classify(man, u8) { const m = md5hex(u8); for (const k of ['DISPLAY', 'MAIN']) if (man.targets[k].in_md5 === m) return { kind: k, md5: m }; return { kind: null, md5: m }; }
// --- both targets, or nothing: never a stock + patched mix ---
async function buildAll(man, display, main, optNames = []) {
  let opts = optNames.map((n) => { const o = man.optional && man.optional[n]; if (!o) throw new Error('unknown option ' + n); return o; });
  if (opts.length > 1) {                       // a combination is its own patch set with its own md5s (gen_patch.py combos)
    const c = man.combos && man.combos[optNames.slice().sort().join('+')];
    if (!c) throw new Error('this combination of options is not offered'); opts = [c];
  }
  const d = await buildTarget(man, 'DISPLAY', display, opts), m = await buildTarget(man, 'MAIN', main, opts);
  const tag = man.build.tag + (optNames.length ? '-' + optNames.slice().sort().join('-').replace(/_/g, '') : '');
  const readme = toBytes(readmeText(man, optNames, md5hex(d), md5hex(m)).replace(/\n/g, '\r\n'));
  const zip = zipStore([{ name: 'FT-710/FT-710_DISPLAY_V0108.SFL', data: d }, { name: 'FT-710/FT-710_MAIN_V0112.SFL', data: m }, { name: 'README.txt', data: readme }]);
  return { display: d, main: m, zip, zipName: 'ft710-sa-' + tag + '.zip', md5: { display: md5hex(d), main: md5hex(m) } };
}
function readmeText(man, optNames, dmd5, mmd5) {
  return ['FT-710 standalone display build ' + man.build.tag + ' (UNOFFICIAL - not from Yaesu, not supported by Yaesu)', '',
    'Made in your browser from YOUR copies of Yaesu\'s official DISPLAY V01-08 and MAIN V01-12 files.',
    'Options: ' + (optNames.length ? optNames.join(', ') : 'none (base build)'), '',
    'FT-710/FT-710_DISPLAY_V0108.SFL  md5 ' + dmd5, 'FT-710/FT-710_MAIN_V0112.SFL     md5 ' + mmd5, '',
    'INSTALL', '1. On the radio: MENU SAVE and MEM LIST SAVE to the SD card first (keep a copy on your computer).',
    '2. Copy the FT-710 folder (only that folder, not this README) to the root of the SD card.',
    '3. On the radio: FUNC > EXTENSION SETTING > SD CARD > FIRMWARE UPDATE. Tick BOTH MAIN and DISPLAY (leave DSP and SDR).',
    '   Never update only one of them.',
    '4. Do not switch off or remove power while it updates. If the radio turns itself off at the end, switch it back on.', '',
    'SWR SCAN TRANSMITS: use it only on frequencies you are licensed for, into an antenna or dummy load.', '',
    'RECOVERY', 'Put Yaesu\'s original FT-710 folder (the two official SFL files) on the SD card, then hold DNR + A/B + QMB',
    'and press POWER until the update (loader) screen appears; update BOTH MAIN and DISPLAY with the official files.', '',
    'CREDITS', 'The changes are our own code. SQ9PD\'s FT-710 mod was the inspiration: we studied what it does and where it connects to',
    'Yaesu\'s firmware, and wrote our own version; none of SQ9PD\'s code is in it. Simulator: Graham NO5IG.',
    'Lettering made from Michroma (Copyright 2011 The Michroma Project Authors) and Barlow (Copyright 2017 The Barlow Project',
    'Authors), SIL Open Font License 1.1, https://scripts.sil.org/OFL', '',
    'This ZIP holds patched Yaesu files. It is for your own radio only: do not pass it on.', ''].join('\n');
}
if (typeof module !== 'undefined') module.exports = { sflDecode, sflEncode, crc32, sflCrc, sflSeal, srecParse, srecFormat, mainImage, packMain, packDisplay, inflateRaw, applyHunks, md5hex, sha256hex, buildTarget, zipStore, latin1, canInflate, classify, buildAll, readmeText };
