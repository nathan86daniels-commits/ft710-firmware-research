// Headless test of the web patcher (LANE-WEB, 18 Dec 2026). Node >= 18. No network.
//   node test.js [--data patch_data.js] [--stock DIR] [--release DIR] [--txrange DIR]
// Builds both targets from Yaesu's stock files with ft710patch.js + patch_data.js and requires:
//   md5 self-test vectors; stock files round-trip; outputs byte-identical to the release (flash/out_sa); a valid ZIP layout;
//   wrong / modified / truncated / swapped inputs refused; TX-range option (if in the data) byte-identical to flash/out_sa_txrange;
//   4K BPF option and the TX range + 4K combination (if in the data) byte-identical to flash/out_sa_bpf4k, out_sa_txrange_bpf4k.
// Exit 0 = all pass.
'use strict';
const fs = require('fs'), path = require('path'), nc = require('crypto'), F = require('./ft710patch.js');
const arg = (n, d) => { const i = process.argv.indexOf(n); return i > 0 ? process.argv[i + 1] : d; };
const ROOT = path.join(__dirname, '..');
const DATA = arg('--data', path.join(__dirname, 'patch_data.js'));
const STOCK = arg('--stock', process.env.FT710_STOCK || require('path').join(__dirname, '..', 'firmware') + '/');
const REL = arg('--release', path.join(ROOT, 'flash/out_sa/FT-710'));
const TXR = arg('--txrange', path.join(ROOT, 'flash/out_sa_txrange/FT-710'));
const BPF = arg('--bpf4k', path.join(ROOT, 'flash/out_sa_bpf4k/FT-710')), TXBPF = arg('--txbpf4k', path.join(ROOT, 'flash/out_sa_txrange_bpf4k/FT-710'));
const ND = 'FT-710_DISPLAY_V0108.SFL', NM = 'FT-710_MAIN_V0112.SFL';
global.window = {}; eval(fs.readFileSync(DATA, 'utf8')); const man = window.FT710_PATCH;
const rd = (p) => new Uint8Array(fs.readFileSync(p));
const md5n = (b) => nc.createHash('md5').update(b).digest('hex');
let fails = 0; const ok = (c, msg) => { console.log((c ? 'PASS ' : 'FAIL ') + msg); if (!c) fails++; };
const eq = (a, b) => a.length === b.length && Buffer.compare(Buffer.from(a), Buffer.from(b)) === 0;
async function refused(what, fn) { try { await fn(); ok(false, what + ' (was accepted)'); } catch (e) { ok(true, what + ': ' + e.message); } }

(async () => {
  const SD = rd(path.join(STOCK, ND)), SM = rd(path.join(STOCK, NM));
  ok(F.md5hex(new Uint8Array(0)) === 'd41d8cd98f00b204e9800998ecf8427e' && F.md5hex(new TextEncoder().encode('abc')) === '900150983cd24fb0d6963f7d28e17f72', 'md5 vectors');
  ok(F.md5hex(SD) === md5n(SD) && F.md5hex(SM) === md5n(SM), 'md5hex == node md5 on both stock files');
  ok(F.crc32(new TextEncoder().encode('123456789')) === 0xCBF43926, 'crc32 vector');
  ok(F.canInflate(), 'DecompressionStream deflate-raw available');
  ok(F.classify(man, SD).kind === 'DISPLAY' && F.classify(man, SM).kind === 'MAIN', 'stock files classified by md5');
  const dd = F.sflDecode(SD.subarray(0x240));
  ok(eq(F.packDisplay(SD, dd), SD) && eq(F.packMain(SM, F.mainImage(F.latin1(F.sflDecode(SM.subarray(0x240))))), SM), 'stock round-trip');

  const t0 = Date.now(); const r = await F.buildAll(man, SD, SM, []);
  console.log('     built in', Date.now() - t0, 'ms:', r.md5.display, r.md5.main, r.zipName);
  ok(r.md5.display === man.targets.DISPLAY.out_md5 && r.md5.main === man.targets.MAIN.out_md5, 'output md5s == manifest');
  if (fs.existsSync(path.join(REL, ND))) ok(eq(r.display, rd(path.join(REL, ND))) && eq(r.main, rd(path.join(REL, NM))), 'outputs byte-identical to ' + REL);
  else ok(false, 'release dir missing: ' + REL);
  // ZIP: parse the central directory back (names, sizes, CRCs, data)
  const z = Buffer.from(r.zip), eo = z.length - 22; ok(z.readUInt32LE(eo) === 0x06054b50, 'zip end record');
  let cdo = z.readUInt32LE(eo + 16); const names = [];
  for (let i = 0; i < z.readUInt16LE(eo + 10); i++) {
    const nl = z.readUInt16LE(cdo + 28), name = z.toString('latin1', cdo + 46, cdo + 46 + nl), lo = z.readUInt32LE(cdo + 42), sz = z.readUInt32LE(cdo + 24);
    const data = z.subarray(lo + 30 + z.readUInt16LE(lo + 26), lo + 30 + z.readUInt16LE(lo + 26) + sz);
    if (F.crc32(data) !== z.readUInt32LE(cdo + 16)) ok(false, 'zip crc ' + name);
    names.push(name); cdo += 46 + nl;
  }
  ok(names.join('|') === 'FT-710/' + ND + '|FT-710/' + NM + '|README.txt', 'zip layout: FT-710/ holds only the two SFLs, README at root');
  if (process.env.ZIP_OUT) fs.writeFileSync(process.env.ZIP_OUT, r.zip);

  // refusals
  await refused('swapped inputs refused', () => F.buildAll(man, SM, SD, []));
  const mod = SD.slice(); mod[0x1000] ^= 1; await refused('modified DISPLAY (1 bit) refused', () => F.buildAll(man, mod, SM, []));
  const modm = SM.slice(); modm[modm.length - 1] ^= 0x40; await refused('modified MAIN refused', () => F.buildAll(man, SD, modm, []));
  await refused('truncated MAIN refused', () => F.buildAll(man, SD, SM.subarray(0, SM.length - 1), []));
  await refused('patched release fed back as input refused', () => F.buildAll(man, r.display, r.main, []));
  await refused('unknown option refused', () => F.buildAll(man, SD, SM, ['nope']));
  const bad = JSON.parse(JSON.stringify(man)); bad.targets.MAIN.out_md5 = '0'.repeat(32);
  await refused('output md5 mismatch refused', () => F.buildAll(bad, SD, SM, []));

  // optional TX range
  if (man.optional && man.optional.tx_range) {
    const o = man.optional.tx_range; ok(o.default === false && /licen/i.test(o.warning), 'tx_range: off by default, warning present');
    const t = await F.buildAll(man, SD, SM, ['tx_range']);
    ok(t.md5.main === o.targets.MAIN.out_md5 && eq(t.display, r.display), 'tx_range: MAIN md5 == manifest, DISPLAY unchanged');
    if (fs.existsSync(path.join(TXR, NM))) ok(eq(t.main, rd(path.join(TXR, NM))), 'tx_range: MAIN byte-identical to ' + TXR);
    ok(/-txrange\.zip$/.test(t.zipName) && /tx_range/.test(Buffer.from(t.zip).toString('latin1')), 'tx_range: zip name + README record the choice');
  } else console.log('     no tx_range option in this data (flash/out_sa_txrange absent at generation)');
  // optional 4K BPF (LANE-4K) and the combination
  if (man.optional && man.optional.bpf4k) {
    const o = man.optional.bpf4k; ok(o.default === false && /4 kHz/.test(o.warning), 'bpf4k: off by default, warning present');
    const t = await F.buildAll(man, SD, SM, ['bpf4k']);
    ok(t.md5.main === o.targets.MAIN.out_md5 && eq(t.display, r.display), 'bpf4k: MAIN md5 == manifest, DISPLAY unchanged');
    if (fs.existsSync(path.join(BPF, NM))) ok(eq(t.main, rd(path.join(BPF, NM))), 'bpf4k: MAIN byte-identical to ' + BPF);
    else ok(false, 'bpf4k: pair dir missing: ' + BPF);
    ok(/-bpf4k\.zip$/.test(t.zipName) && /bpf4k/.test(Buffer.from(t.zip).toString('latin1')), 'bpf4k: zip name + README record the choice');
    const d4 = []; for (let i = 0; i < t.main.length && d4.length < 99; i++) if (t.main[i] !== r.main[i]) d4.push(i);
    ok(d4.length > 0, 'bpf4k: MAIN SFL differs from the base');
    if (man.optional.tx_range) {
      const c = man.combos && man.combos['bpf4k+tx_range']; ok(!!c, 'bpf4k+tx_range: combination present');
      for (const order of [['tx_range', 'bpf4k'], ['bpf4k', 'tx_range']]) {
        const b = await F.buildAll(man, SD, SM, order);
        ok(c && b.md5.main === c.targets.MAIN.out_md5 && eq(b.display, r.display), 'combo ' + order.join('+') + ': MAIN md5 == manifest, DISPLAY unchanged');
        if (fs.existsSync(path.join(TXBPF, NM))) ok(eq(b.main, rd(path.join(TXBPF, NM))), 'combo ' + order.join('+') + ': MAIN byte-identical to ' + TXBPF);
        else ok(false, 'combo: pair dir missing: ' + TXBPF);
        ok(/-bpf4k-txrange\.zip$/.test(b.zipName), 'combo: zip name ' + b.zipName);
      }
    }
    const nc2 = JSON.parse(JSON.stringify(man)); delete nc2.combos;
    if (nc2.optional.tx_range) await refused('combination without a combos entry refused', () => F.buildAll(nc2, SD, SM, ['tx_range', 'bpf4k']));
  } else console.log('     no bpf4k option in this data (flash/out_sa_bpf4k absent at generation)');
  console.log(fails ? 'TEST: FAIL (' + fails + ')' : 'TEST: PASS'); process.exit(fails ? 1 : 0);
})().catch((e) => { console.log('TEST: FAIL', e.stack); process.exit(1); });
