/* SPDX-License-Identifier: MPL-2.0
 * Installation depuis la page. Le protocole (fm1ports.js, fm1pkg.js, fm1ota.js) vient de fm1-base,
 * Copyright (C) 2026 Charles Vestal et contributeurs, MPL-2.0, repris tel quel. */
// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Charles Vestal
// Copyright (C) 2026 Chris Farrell (the FM-1's usual port names, and other ports asked only once allowed: from
//   fm-static, github.com/seajaysec/fm-static, by his permission under MPL-2.0: seajaysec/fm-static#1)
//
// Finding FM-1s on Web MIDI, one copy for every page: fm1-base's installer (through fm1ota.js) and backup page, and
// the FM-1 Screen Reader's page (fm1-reader web/reader.js). fm1-reader keeps a copy of this file, made and checked by
// its tools/sync_announce.sh: change it here.
//
// A port is asked who it is in one of two ways:
//  - The screen reader's HELLO (fm1-reader PROTOCOL.md): F0 7D 53 52 01 01 F7. 7D is the ID for non-commercial use,
//    which other gear ignores, so a HELLO goes to every port, ASK_TRIES times while the port stays plugged in. Every
//    firmware on fm1-base answers it (device/announce.c) with its name and the link to its words file, whatever its
//    port is called. M-VAVE's firmware and the update loader don't.
//  - The update protocol's identity query (fm1ota.js handshake): M-VAVE's own SysEx, which the stock firmware and the
//    loader answer too. It goes only to an askable port: one with a usual name (PORT_NAMES), one the user picked, or
//    one that answered a HELLO.
// A HELLO answer is told from the HELLO itself by the name in it: a loopback (macOS's IAC bus, a DAW's MIDI through)
// sends the HELLO back as it went out, with no name.

// port names asked without being picked (any case, part of the name). "FM1": the Open firmware's "FM1 Community"
// The FM-1 firmwares of the family name their own port after themselves (an FM-1 running one shows as that name alone):
// "optimist", "sloop", "melodee", "loom-8" / "loom8", as tools/fm1ports.py asks them too.
const PORT_NAMES = ["fm-1", "fm1", "felucca", "ota", "composite", "sinco", "usb-midi", "optimist", "sloop", "melodee", "loom-8", "loom8"];
function usualName(name, names = PORT_NAMES) {
  const n = (name || "").toLowerCase();
  return names.some((p) => n.includes(p));
}

// never a Bluetooth MIDI port: an FM-1 paired over Bluetooth shows one beside its USB port, an install or a backup over
// it is not offered, and it answers nothing asked of it. bluetooth = true: a list the user picks from by hand (the mirror
// page's two drop-downs) keeps them, after the others
const IS_BLUETOOTH = (name) => /bluetooth/i.test(name || "");
const livePorts = (map, bluetooth = false) => {
  const live = [...map.values()].filter((p) => p.state !== "disconnected" && (bluetooth || !IS_BLUETOOTH(p.name)));
  return bluetooth ? [...live.filter((p) => !IS_BLUETOOTH(p.name)), ...live.filter((p) => IS_BLUETOOTH(p.name))] : live;
};

// an input's output: the one with its name; else the only one with its name but for a number at the end (Windows
// numbers each port); else the only output there is. null: none. A Bluetooth input (picked by hand) looks among the
// Bluetooth outputs too
function outputFor(access, input) {
  const outs = livePorts(access.outputs, IS_BLUETOOTH(input.name));
  const bare = (s) => (s || "").replace(/\s+\d+$/, "");
  const same = outs.filter((o) => bare(o.name) === bare(input.name));
  return outs.find((o) => o.name === input.name) || (same.length === 1 ? same[0] : null) ||
    (outs.length === 1 ? outs[0] : null);
}

// every plugged-in input that has an output: [{ name, input, output }]
function pairs(access) {
  return livePorts(access.inputs).map((input) => ({ name: input.name || "", input, output: outputFor(access, input) }))
    .filter((p) => p.output);
}

// ---------------------------------------------------------------- the screen reader's HELLO (fm1-reader PROTOCOL.md)
const SR = [0x7D, 0x53, 0x52];
const SR_HELLO = 1, SR_BYE = 2, SR_WHERE = 3, SR_SAY = 16, SR_VER = 1;
const ASK_TRIES = 3;
const srFrame = (cmd, ...args) => [0xF0, ...SR, cmd, ...args, 0xF7];
const isSr = (d) => !!d && d[0] === 0xF0 && d[1] === SR[0] && d[2] === SR[1] && d[3] === SR[2];

// a HELLO answer -> { name, words } (words: the https link to its words file, or ""), or null when it is none: a
// HELLO sent back by a loopback has no name
function srHello(d) {
  if (!isSr(d) || d[4] !== SR_HELLO || d[d.length - 1] !== 0xF7) return null;
  const [name = "", words = ""] = String.fromCharCode(...Array.from(d.slice(6, d.length - 1)).filter((b) => b < 128))
    .split("\0");
  if (!name) return null;
  return { name, words: /^https:\/\/[^\s"']+\.json$/.test(words) ? words : "" };
}

// which outputs a HELLO goes to now: every output ASK_TRIES times after it appears, then only the ones that answered
// (a reader keeps those listening). Other gear on the computer gets three short SysEx it ignores, not one every two
// seconds. forget(id) when a port is unplugged or lost: it is asked again
class Asking {
  constructor(tries = ASK_TRIES) { this.tries = tries; this.n = new Map(); }
  due(output, answered = false) {
    const k = this.n.get(output.id) || 0;
    if (!answered && k >= this.tries) return false;
    this.n.set(output.id, k + 1);
    return true;
  }
  forget(id) { this.n.delete(id); }
  clear() { this.n.clear(); }
}

// one search: the port pairs that answer a HELLO -> [{ name, firmware, words, input, output }] (firmware: the name
// and version it gives, e.g. "X0X 1.1"). Asks up to `tries` times, `ms` apart, stopping when every port has answered;
// skip(name): ports not to ask. No BYE after it: a device stops by itself 5 s after the last HELLO, and a BYE would
// also stop a reader page that is listening to it
async function askAll(access, { ms = 500, tries = ASK_TRIES, skip = () => false } = {}) {
  const ps = pairs(access).filter((p) => !skip(p.name));
  const got = new Map();
  const ears = ps.map((p) => [p, (e) => {
    const h = srHello(e.data);
    if (h && !got.has(p.input)) got.set(p.input, { name: p.name, firmware: h.name, words: h.words, input: p.input, output: p.output });
  }]);
  for (const [p, f] of ears) {
    try { await p.input.open(); } catch (_) { /* taken: it answers nothing */ }
    p.input.addEventListener("midimessage", f);
  }
  try {
    for (let t = 0; t < tries && got.size < ps.length; t++) {
      const sent = new Set();
      for (const p of ps) {
        if (got.has(p.input) || sent.has(p.output)) continue;
        sent.add(p.output);
        try { p.output.send(srFrame(SR_HELLO, SR_VER)); } catch (_) { /* unplugged */ }
      }
      await new Promise((r) => setTimeout(r, ms));
    }
  } finally {
    for (const [p, f] of ears) p.input.removeEventListener("midimessage", f);
  }
  return [...got.values()];
}

// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Charles Vestal
// Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
// Copyright (C) 2026 Chris Farrell (checkUfw: from fm-static, github.com/seajaysec/fm-static, MPL-2.0 by his permission, seajaysec/fm-static#1)
//
// FM-1 .fwsc packages in the browser: the package identity and the image the
// device reads during an update.

const BLOCKS = 20, BLK = 0x30, KEEP = 0x2F;

// the package identity ("FM-1_904"): one marker byte after each of the first 20 blocks
function productOf(fwsc) {
  if (fwsc.length < BLOCKS * BLK) throw new Error("not an FM-1 package (too short)");
  let s = "";
  for (let i = 0; i < BLOCKS; i++) {
    const m = fwsc[i * BLK + KEEP];
    if (m !== 0x7D) s += String.fromCharCode((m - i - 1) & 0xFF);
  }
  return s;
}

// the image the device addresses during an update: the .fwsc without the 20 marker bytes
function logicalImage(fwsc) {
  const out = new Uint8Array(fwsc.length - BLOCKS);
  for (let i = 0; i < BLOCKS; i++) out.set(fwsc.subarray(i * BLK, i * BLK + KEEP), i * KEEP);
  out.set(fwsc.subarray(BLOCKS * BLK), BLOCKS * KEEP);
  return out;
}

const T16 = new Uint16Array(256);
for (let i = 0; i < 256; i++) {
  let c = i << 8;
  for (let k = 0; k < 8; k++) c = c & 0x8000 ? (c << 1) ^ 0x1021 : c << 1;
  T16[i] = c & 0xFFFF;
}
const crc16 = (d) => { let c = 0; for (let i = 0; i < d.length; i++) c = ((c << 8) & 0xFFFF) ^ T16[((c >> 8) ^ d[i]) & 0xFF]; return c; };
const ufwDec = (b, n) => { for (let i = 0, k = 0xFFFF; i < n; i++) { b[i] ^= k & 0xFF; k = ((k << 1) ^ (k & 0x8000 ? 0x1021 : 0)) & 0xFFFF; } return b; };

// the part types whose CRC is crc16 of the part's bytes as stored (bsp/tools/fm1pkg.py ufw() writes types 0 flash.bin
// and 100 ota.bin so; M-VAVE's V15 stock file has 2 info.log, empty, and 255 tail.bin so too). M-VAVE's other parts
// (50 USR, 52 isd_config.ini, 161 blimit.bin, 251 script.ver) carry a CRC that is not crc16 of the stored bytes, nor of
// them deciphered, padded to the entry's size or 512, or seeded 0xFFFF (measured on V15); its scheme is unknown, and
// the FM-1's loader (bsp chip/ota.c ota_ufw) reads only types 0 and 100 from the list, so those parts are only
// required to lie inside the image
const CHECKED_TYPES = new Set([0, 2, 100, 255]);

// a damaged or wrong file, caught before anything is sent: the UFW header's CRC, its entry list's, and each part's
// (bsp/tools/fm1pkg.py ufw() writes them), for the part types in CHECKED_TYPES; every other part must lie inside
// the image. Throws an Error saying which; returns nothing when all match
function checkUfw(image) {
  const rd16 = (b, o) => b[o] | (b[o + 1] << 8);
  const rd32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
  if (image.length < 0x40) throw new Error("not an FM-1 package (too short)");
  const h = ufwDec(image.slice(0, 0x40), 0x40);
  if (crc16(h.subarray(2, 0x40)) !== rd16(h, 0)) throw new Error("not an FM-1 package (header checksum)");
  const n = rd16(h, 8), end = 0x40 + n * 0x50;
  if (!n || end > image.length || crc16(image.subarray(0x40, end)) !== rd16(h, 2)) throw new Error("the package's list of parts is damaged");
  for (let i = 0; i < n; i++) {
    const e = ufwDec(image.slice(0x40 + i * 0x50, 0x90 + i * 0x50), 0x50);
    const off = rd32(e, 8), len = rd32(e, 12);
    const type = rd16(e, 0);
    if (off + len > image.length) throw new Error(`the package is damaged (part ${type} outside the file)`);
    if (CHECKED_TYPES.has(type) && crc16(image.subarray(off, off + len)) !== rd16(e, 4))
      throw new Error(`the package is damaged (part ${type} checksum)`);
  }
}

// the UFW entries of a logical image, by type (0 flash.bin, 100 ota.bin): {off, len}. The header and the
// entry list are ciphered with key 0xFFFF (felucca-bsp chip/ota.c ota_jl_enc); the CRCs are not checked here
function ufwEntries(image) {
  const dec = (off, n) => ufwDec(image.slice(off, off + n), n);
  const rd16 = (b, o) => b[o] | (b[o + 1] << 8);
  const rd32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
  const out = {};
  const n = Math.min(rd16(dec(0, 0x40), 8), 11);
  for (let i = 0; i < n; i++) {
    const e = dec(0x40 + i * 0x50, 0x50);
    out[rd16(e, 0)] = { off: rd32(e, 8), len: rd32(e, 12) };
  }
  return out;
}

// M-VAVE's stock files (the .fwsc as downloaded) whose SHA-256 is pinned, by the product they carry (V15 and V16, as felucca-bsp's tools/fm1_rescue.py pins them). A file that says it is
// one of these must be that very file, byte for byte: the digest covers every file in it, the loader and the layout, so
// nothing else needs parsing. Other versions of M-VAVE's firmware are not pinned (checkUfw and the FM-1 itself check them)
const STOCK_FILES = {
  "FM-1_015": { size: 699956, sha256: "db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a" },   // V15
  "FM-1_016": { size: 718196, sha256: "d017fb65e70aca97ee29d944470c3515a74581df5c0576bf70de917c7b2b61d5" },   // V16 (felucca-bsp tools/fm1_rescue.py's STOCK)
};

async function sha256hex(bytes) {
  const d = await crypto.subtle.digest("SHA-256", bytes);
  return [...new Uint8Array(d)].map((x) => x.toString(16).padStart(2, "0")).join("");
}

// a stock file by its checksum: true when its product is pinned and the size and SHA-256 are the pinned ones, false when
// the product has no pinned checksum; throws an Error (code "modified") when it is pinned and the file differs
function stockChecksum(product, size, sha256) {
  const pin = STOCK_FILES[product];
  if (!pin) return false;
  if (size !== pin.size || sha256 !== pin.sha256) {
    const e = new Error(`the file says it is ${product} but it is not M-VAVE's file (size or SHA-256 differs)`);
    e.code = "modified";
    throw e;
  }
  return true;
}

// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Charles Vestal
// Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
// Copyright (C) 2026 Chris Farrell (finding the FM-1 under any port name, M-VAVE's Open firmware's identities, resume's
//   return check: from fm-static, github.com/seajaysec/fm-static, by his permission under MPL-2.0:
//   seajaysec/fm-static#1)
//
// The FM-1 USB-MIDI update protocol (M-UPGRADE compatible) over WebMIDI. Ports are found with fm1ports.js.
// Step 1: the running firmware reads parts of the package and stages the update
// loader. Step 2: the loader reads the whole image and writes it. In both steps
// the device sends cmd 0x30 read requests on the logical image and we answer.
// Step 2 is the fast install when the loader can (felucca-bsp loader/ldr_core.c, LDR_FAST_CHUNK): before the upgrade
// command we say cmd 0x31 [1, 4096]; a loader that answers it within 0.5 s reads a table of flash.bin's 4 KiB sectors
// (CRC16, CRC-32) at 0xD0000000 + flash.bin's offset, checks it against the package before anything is erased, and asks
// only for the sectors that differ, 4 KiB at a time (a cut-off install resumes: what was written is skipped); it says
// how far it compared with cmd 0x32 [sectors compared, all]. A loader that says nothing gets the classic protocol,
// unchanged; a package without a Felucca loader (M-VAVE's firmware: M-VAVE's loader) never hears the hello.


const HS_QUERY = [0xF0, 0x00, 0x32, 0x45, 0x00, 0x00, 0x00, 0x40, 0x7F, 0xF7];
// the handshake with the one-byte body 01 (00 59 11, length 1, 01, checksum FE): a firmware on felucca-bsp's chip/ota.c
// answers HS_QUERY with its name, '_' and three digits only ("FM-1_601": M-UPGRADE 3.11 refuses more) and this one with
// its whole identity ("FM-1_6010000"). M-VAVE's firmware, the update loaders and older builds don't answer it.
// (PERF-1's scheme: its installers and ours ask the same way)
const HS_FULL = [0xF0, 0x00, 0x32, 0x45, 0x08, 0x00, 0x00, 0x40, 0x00, 0x7E, 0x01, 0xF7];
const UPGRADE = [0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7];
const MAXDATA = 512;
const FAST_CMD = 0x31, CHECK_CMD = 0x32, FAST_CHUNK = 4096, TABLE = 0xD0000000, TABLE_END = 0xE0000000;
const LOADER_MARK = [..."FELUCCA-LOADER-1"].map((c) => c.charCodeAt(0));
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const IS_OTA = (id) => /^ota-/i.test(id.model);


// M-VAVE's FM1 Open firmware (V10, 2026-10): its updater takes only a package it has been told about
// first (cmd 49 reads its state, cmd 50 arms it with the image length and the package's SHA-256); then
// the update runs as usual. Only M-VAVE's own FM-1 firmware is installed over it: its loader rewrites the
// whole flash, boot head included, which returns the FM-1 to stock.
const OPEN_RE = /^FM1_(OFFICIAL_OPEN|COMMUNITY_\d+)$/;
// M-VAVE's own Open firmware reports "FM-1_80000" and two digits (V14: FM-1_8000014; M-VAVE's Workbench treats it as
// open too); its update loader names itself "ota-FM1C_" and a build id in hex, not digits
const MVAVE_OPEN_RE = /^FM-1_80000\d\d$/;
const OPEN_LOADER_RE = /^ota-FM1C_[0-9a-f]+$/;
// The ports asked (fm1ports.js): a usual name (PORT_NAMES), a port the page allows (allow), one that appears during an
// update (see watch), or one that answers the screen reader's HELLO (answering: every fm1-base firmware does)
// M-VAVE's FM-1 firmware, any version: "FM-1_0" and two digits ("FM-1_016"; fm1-base's dev builds are
// "FM-1_x00", its releases longer; m-bootloader's installer is FM-1_099). Whether a package is safe to write is the device's to check
// (felucca-bsp chip/ota.c: a well-made writer, a bootable boot area), not a list of known files
const IS_STOCK = (product) => /^FM-1_0\d\d$/.test(product) && product !== "FM-1_099";

// the update loader of M-VAVE's own firmware: the stock one ("ota-FM-1_0" and two digits) and the Open firmware's (OPEN_LOADER_RE).
// Their layout of the image may differ from the one this package was made for, so a device found waiting in one of them is
// written only a package of M-VAVE's own firmware (IS_STOCK: the return to the stock firmware), never another firmware's
const IS_MVAVE_LOADER = (id) => /^ota-FM-1_0\d\d$/i.test(id.text) || OPEN_LOADER_RE.test(id.text);

// errors carry a code the pages translate: notfound, model, stopped, noloader, lost, noreturn,
// mismatch (detail: the identity the device reports), badreq, foreign (detail: the loader's identity)
function fail(code, msg, detail = "") { const e = new Error(msg); e.code = code; e.detail = detail; return e; }

function pack7(data) {
  const out = []; let acc = 0, nb = 0;
  for (const b of data) {
    acc |= b << nb; nb += 8;
    while (nb >= 7) { out.push(acc & 0x7F); acc >>>= 7; nb -= 7; }
  }
  if (nb) out.push(acc & 0x7F);
  return out;
}

function unpack7(s) {
  const out = []; let acc = 0, nb = 0;
  for (const b of s) {
    acc |= (b & 0x7F) << nb; nb += 7;
    while (nb >= 8) { out.push(acc & 0xFF); acc >>>= 8; nb -= 8; }
  }
  return out;
}

function response(addr, data, fl = 0) {
  const len = data.length;
  const body = [0x00, 0x59, 0x30, (len + 8) & 0xFF, ((len + 8) >> 8) & 0xFF, 0, fl,
    addr & 0xFF, (addr >>> 8) & 0xFF, (addr >>> 16) & 0xFF, (addr >>> 24) & 0xFF,
    len & 0xFF, (len >> 8) & 0xFF, 0, ...data];
  let s = 0;
  for (let i = 6; i < body.length; i++) s += body[i];
  body.push(~s & 0xFF);
  return [0xF0, ...pack7(body), 0xF7];
}

function parseRequest(pkt) {
  if (pkt[0] !== 0xF0 || pkt[pkt.length - 1] !== 0xF7) return null;
  const u = unpack7(pkt.slice(1, -1));
  if (u.length !== 15 || u[0] !== 0 || u[1] !== 0x59 || u[2] !== 0x30) return null;
  let s = 0;
  for (let i = 6; i < 14; i++) s += u[i];
  if ((~s & 0xFF) !== u[14]) return null;
  return { fl: u[6], addr: (u[7] | (u[8] << 8) | (u[9] << 16) | (u[10] << 24)) >>> 0, len: u[11] | (u[12] << 8) | (u[13] << 16) };
}

function parseIdentity(pkt) {
  const d = unpack7(pkt.slice(1, -1));
  if (d.length !== 34 || d[0] !== 0 || d[1] !== 0x59 || d[2] !== 0x11) return null;
  const z = d.indexOf(0, 6);                     // the text up to its first zero (bytes after it may carry data)
  const txt = String.fromCharCode(...d.slice(6, z < 0 || z > 33 ? 33 : z));
  if (OPEN_RE.test(txt)) return { text: txt, model: "FM-1", version: 0, open: true };
  if (OPEN_LOADER_RE.test(txt)) return { text: txt, model: "ota-FM1C", version: 0, open: true };
  const m = /^([^_]+)_(\d+)$/.exec(txt);
  if (!m) return null;
  return { text: txt, model: m[1], version: parseInt(m[2], 10), ...(MVAVE_OPEN_RE.test(txt) ? { open: true } : {}) };
}

// the resource region (device/res.c; fm1.toml resources): NAME-res.bin, written after an update as a restore is
// (web/backup): RES_REQ with the payload's length and CRC-32, then the FM-1's reads (the payload's offsets) until it
// reads RES_OK, or RES_FAIL | its code. After Melodee's web/fm1res.js and its installer step (Kerem Kilic, Ellic
// Studio; used in fm1-base under MPL-2.0 with permission)
const RES_REQ = 0x44, RES_MAGIC = 0x31534552, RES_HEAD = 32, RES_OK = 0xC0000000, RES_FAIL = 0xCF000000;
const CRC32_T = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; }
  return t;
})();
function crc32(d) {                                // zlib's
  let c = 0xFFFFFFFF;
  for (let i = 0; i < d.length; i++) c = CRC32_T[(c ^ d[i]) & 0xFF] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}
const rd32 = (b, o) => (b[o] | b[o + 1] << 8 | b[o + 2] << 16 | b[o + 3] << 24) >>> 0;
const le32 = (v) => [v & 0xFF, (v >>> 8) & 0xFF, (v >>> 16) & 0xFF, (v >>> 24) & 0xFF];
// a NAME-res.bin, its header checked (magic, the header's CRC, the payload's length and CRC) -> {payload, crc};
// throws (code "resbad") on anything else (tools/fm1_resources.py payload_of)
function resPayload(region) {
  const bad = () => fail("resbad", "not a resource file, or a damaged one");
  if (region.length < RES_HEAD || rd32(region, 0) !== RES_MAGIC || rd32(region, 28) !== crc32(region.subarray(0, 28))) throw bad();
  const len = rd32(region, 4), crc = rd32(region, 8), payload = region.subarray(RES_HEAD, RES_HEAD + len);
  if (payload.length !== len || crc32(payload) !== crc) throw bad();
  return { payload, crc };
}

// one MIDI in/out pair with a SysEx queue
class Link {
  constructor(input, output) {
    this.input = input; this.output = output; this.q = []; this.waiter = null;
    input.onmidimessage = (ev) => {
      if (ev.data[0] !== 0xF0) return;
      this.q.push(Array.from(ev.data));
      if (this.waiter) { const w = this.waiter; this.waiter = null; w(); }
    };
  }
  get lost() { return this.input.state === "disconnected" || this.output.state === "disconnected"; }
  // false when the port is gone (unplugged): WebMIDI throws on a disconnected output
  send(bytes) {
    try { this.output.send(bytes); return true; } catch (_) { return false; }
  }
  drain() { this.q.length = 0; }
  async read(ms) {
    if (!this.q.length) {
      let tm;
      await Promise.race([new Promise((r) => { this.waiter = r; }), new Promise((r) => { tm = setTimeout(r, ms); })]);
      clearTimeout(tm);
      this.waiter = null;
    }
    return this.q.shift() || null;
  }
  close() { this.input.onmidimessage = null; }
}

// send a handshake -> the identity answered, null (no answer in ms), false (the send failed)
async function ask(link, query, ms) {
  if (!link.send(query)) return false;
  const end = Date.now() + ms;
  while (Date.now() < end) {
    const p = await link.read(end - Date.now());
    if (!p) break;
    const id = parseIdentity(p);
    if (id) return id;
  }
  return null;
}

// the identity: HS_QUERY, then HS_FULL when the answer is NAME_ and three digits (a firmware on chip/ota.c tells its
// whole identity so); the plain answer when nothing answers HS_FULL (M-VAVE's, an older build)
// the identity a device answered is the package's: the whole of it, or NAME_ and three digits that start it (a firmware
// that never answered HS_FULL; fm1_install.py's check, the same)
const sameId = (text, product) => text === product || (/^[^_]+_\d{3}$/.test(text) && product.startsWith(text));

async function handshake(link, tries = 3) {
  link.drain();
  for (let t = 0; t < tries; t++) {
    const id = await ask(link, HS_QUERY, 1000);
    if (id === false) return null;
    if (id === null) continue;
    if (IS_OTA(id) || !/^[^_]+_\d{3}$/.test(id.text)) return id;
    const full = await ask(link, HS_FULL, 600);
    return full && full.model === id.model && full.text.startsWith(id.text) ? full : id;
  }
  return null;
}

function frame(cmd, payload = []) {
  let s = 0;
  for (const b of payload) s += b;
  return [0xF0, ...pack7([0x00, 0x59, cmd, payload.length & 0xFF, payload.length >> 8, 0, ...payload, ~s & 0xFF]), 0xF7];
}

const FAST_HELLO = frame(FAST_CMD, [1, FAST_CHUNK & 0xFF, FAST_CHUNK >> 8]);

// any frame in the update protocol's framing, its checksum checked -> {cmd, body}, or null
function parseFrame(pkt) {
  if (pkt[0] !== 0xF0 || pkt[pkt.length - 1] !== 0xF7) return null;
  const u = unpack7(pkt.slice(1, -1));
  if (u.length < 7 || u[0] !== 0 || u[1] !== 0x59) return null;
  const n = u[3] | (u[4] << 8) | (u[5] << 16);
  if (u.length !== 7 + n) return null;
  let s = 0;
  for (let i = 6; i < 6 + n; i++) s += u[i];
  return (~s & 0xFF) === u[6 + n] ? { cmd: u[2], body: u.slice(6, 6 + n) } : null;
}

// the UFW's CRC16 (XMODEM: poly 0x1021, init 0), as felucca-bsp chip/ota.c ota_crc16
const UFW_CRC16_T = (() => {
  const t = new Uint16Array(256);
  for (let n = 0; n < 256; n++) { let c = n << 8; for (let k = 0; k < 8; k++) c = c & 0x8000 ? (c << 1) ^ 0x1021 : c << 1; t[n] = c & 0xFFFF; }
  return t;
})();
function ufwCrc16(d, c = 0) {   // (not crc16: fm1pkg.js has one, and the installer page inlines both)
  for (let i = 0; i < d.length; i++) c = (UFW_CRC16_T[((c >> 8) ^ d[i]) & 0xFF] ^ (c << 8)) & 0xFFFF;
  return c;
}

// the fast install's table: n entries, one per 4 KiB sector of the image from off: [CRC16, CRC-32] little-endian
function sectorTable(image, off, n) {
  const t = [];
  for (let k = 0; k < n; k++) {
    const sec = image.subarray(off + k * FAST_CHUNK, off + (k + 1) * FAST_CHUNK), c = ufwCrc16(sec);
    t.push(c & 0xFF, c >> 8, ...le32(crc32(sec)));
  }
  return t;
}

// the package brings a Felucca update loader (its marker): only that loader hears the fast install's hello
function hasLoader(image) {
  outer: for (let i = image.indexOf(LOADER_MARK[0]); i >= 0 && i + LOADER_MARK.length <= image.length;
    i = image.indexOf(LOADER_MARK[0], i + 1)) {
    for (let k = 1; k < LOADER_MARK.length; k++) if (image[i + k] !== LOADER_MARK[k]) continue outer;
    return true;
  }
  return false;
}

// the fast install's word: true when the loader answers it within 0.5 s (it holds for the next session); an older
// loader, or one still in a fast session it kept (it asks 4 KiB all the same: serve takes them), says nothing
async function fastHello(link) {
  link.drain();
  if (!link.send(FAST_HELLO)) return false;
  const end = Date.now() + 500;
  while (Date.now() < end) {
    const p = await link.read(end - Date.now());
    if (!p) break;
    const f = parseFrame(p);
    if (f && f.cmd === FAST_CMD && f.body.length === 3 && f.body[0] === 1 && (f.body[1] | (f.body[2] << 8)) >= FAST_CHUNK) return true;
  }
  return false;
}

// send a command -> the payload of its reply, or null
async function query(link, cmd, payload = []) {
  link.drain();
  if (!link.send(frame(cmd, payload))) return null;
  const end = Date.now() + 1500;
  while (Date.now() < end) {
    const p = await link.read(end - Date.now());
    if (!p) break;
    if (p[0] !== 0xF0 || p[p.length - 1] !== 0xF7) continue;
    const u = unpack7(p.slice(1, -1));
    if (u.length < 7 || u[0] !== 0 || u[1] !== 0x59 || u[2] !== cmd) continue;
    let s = 0;
    for (let i = 6; i < u.length; i++) s += u[i];
    if ((s & 0xFF) === 0xFF) return u.slice(6, 6 + (u[3] | (u[4] << 8)));
  }
  return null;
}

class Updater {
  constructor(access, log) {
    this.access = access;
    this.log = log || (() => {});
    this.names = PORT_NAMES.slice();        // the usual names (setNames adds the user's own)
    this.allowed = new Set();               // ports the user picked although their names are none of the usual ones
    this.baseline = null;                   // the ports when an update started (watch)
    this.answered = new Set();              // ports found by answering() (a page may remember them, as the user's picks)
    this.classic = false;                   // never the fast install (write)
    this.pause = 10;                        // ms before each answer of the classic protocol (tests: 0)
  }

  setNames(list) { this.names = [...PORT_NAMES, ...list.map((x) => String(x).trim().toLowerCase()).filter(Boolean)]; }
  allow(name) { this.allowed.add(name); }
  usual(name) { return usualName(name, this.names); }

  // the port names now: an FM-1 restarting into its update loader and back can come back under another name (the loader
  // has another USB id, and macOS names a port from its own cache, by USB id and socket). Until unwatch(), a port that
  // was not there now is asked too
  watch() { this.baseline = new Set(livePorts(this.access.inputs).map((i) => i.name || "")); }
  unwatch() { this.baseline = null; }

  // the port names that have an input and an output, whatever they are called (for a list to pick from)
  ports() { return [...new Set(pairs(this.access).map((p) => p.name))].filter((n) => !IS_BLUETOOTH(n)); }

  // never probe other gear: a usual name, a port the user allowed or that answered a HELLO, or one that appeared during
  // an update; never a Bluetooth MIDI port
  askable(name) { return !IS_BLUETOOTH(name) && (this.usual(name) || this.allowed.has(name) || (!!this.baseline && !this.baseline.has(name || ""))); }

  // FM-1s on ports of any name: the ones that answer the screen reader's HELLO (fm1ports.js askAll; every fm1-base
  // firmware does), allowed from then on -> their port names (also kept in this.answered)
  async answering() {
    const got = await askAll(this.access, { skip: (n) => this.askable(n) || IS_BLUETOOTH(n) });
    for (const g of got) { this.allow(g.name); this.answered.add(g.name); }
    return got.map((g) => g.name);
  }

  // find(), and when nothing answers on the ports asked, again after asking the others for a HELLO
  async findAny(filter) {
    return (await this.find(filter)) || ((await this.answering()).length ? await this.find(filter) : null);
  }

  // ask one port who it is (allowing it): -> its identity, or null
  async probe(name) {
    this.allow(name);
    const dev = await this.find(null, name);
    if (!dev) return null;
    dev.link.close();
    return dev.id;
  }

  // every in/out pair with the same port name that answers the handshake (only: the port called only)
  async find(filter, only) {
    for (const input of livePorts(this.access.inputs)) {
      if (IS_BLUETOOTH(input.name) || (only != null ? input.name !== only : !this.askable(input.name))) continue;
      const output = outputFor(this.access, input);
      if (!output) continue;
      try { await input.open(); await output.open(); } catch (_) { continue; }
      const link = new Link(input, output);
      const id = await handshake(link, 2);
      if (id && (!filter || filter(id))) return { link, id, name: input.name };
      link.close();
    }
    return null;
  }

  // a device back from an update that answered only NAME_ and three digits, the start of the identity it should have
  // (product): asked again for its whole identity, for up to ms. Its first boot can be slow to answer HS_FULL (a
  // firmware setting up its store after another firmware's: flash erased with the interrupts off), and handshake waits
  // only 600 ms for it. The link closed after.
  async settle(back, product, ms = 10000) {
    const end = Date.now() + ms;
    while (back.id.text !== product && product.startsWith(back.id.text) && Date.now() < end) {
      await sleep(500);
      const full = await ask(back.link, HS_FULL, 1500);
      if (full === false) break;
      if (full && full.model === back.id.model && full.text.startsWith(back.id.text)) back.id = full;
    }
    back.link.close();
  }

  async waitFor(filter, ms) {
    const end = Date.now() + ms;
    while (Date.now() < end) {
      const dev = await this.find(filter);
      if (dev) return dev;
      await sleep(1000);
    }
    return null;
  }

  // serve read requests until the device asks for one of the finish addresses; stops early
  // when the port disappears (lost: true) instead of waiting out idleMs. The update loader (opt.loader) may also ask
  // 4 KiB reads and the sector table (the fast install: one it said yes to, opt.fast, or a fast session it kept) and
  // say how far it compared (cmd 0x32 -> opt.onCheck(k, n)); onProgress(served, bytes, addr, len)
  async serve(link, image, finishAddr, idleMs, onProgress, opt = {}) {
    let served = 0, bytes = 0, last = Date.now();
    for (;;) {
      const pkt = await link.read(1000);
      if (!pkt) {
        if (link.lost) return { served, finished: false, lost: true };
        if (Date.now() - last > idleMs) return { served, finished: false };
        continue;
      }
      const r = parseRequest(pkt);
      if (!r) {
        const f = opt.loader && opt.onCheck ? parseFrame(pkt) : null;
        if (f && f.cmd === CHECK_CMD && f.body.length === 4) {
          last = Date.now();
          opt.onCheck(f.body[0] | (f.body[1] << 8), f.body[2] | (f.body[3] << 8));
        }
        continue;
      }
      last = Date.now();
      if (r.addr === 0xE0000000 || r.addr === 0xF0000000) {
        link.send(response(r.addr, [...new TextEncoder().encode("success"), 0]));
        if (r.addr === finishAddr) return { served, finished: true };
        continue;
      }
      let data;
      if (opt.loader && r.addr >= TABLE && r.addr < TABLE_END) {
        const off = r.addr - TABLE, n = Math.floor(r.len / 6);
        if (!r.len || r.len % 6 || r.len > FAST_CHUNK || off + n * FAST_CHUNK > image.length) throw fail("badreq", `bad table request ${off.toString(16)}+${r.len}`);
        data = sectorTable(image, off, n);
      } else {
        if (r.len > (opt.loader ? FAST_CHUNK : MAXDATA) || r.addr + r.len > image.length) throw fail("badreq", `bad request ${r.addr.toString(16)}+${r.len}`);
        data = Array.from(image.subarray(r.addr, r.addr + r.len));
      }
      if (!opt.fast && this.pause) await sleep(this.pause);
      if (!link.send(response(r.addr, data, r.fl))) {
        return { served, finished: false, lost: true };
      }
      served++;
      bytes += r.len;
      if (onProgress) onProgress(served, bytes, r.addr, r.len);
    }
  }

  // full install: running firmware -> loader -> new firmware
  async install(image, product, onStep, sha256) {
    const step = onStep || (() => {});
    const dev = await this.findAny((id) => !IS_OTA(id));
    if (!dev) throw fail("notfound", "FM-1 not found (USB cable, and no other app using it?)");
    const [model] = product.split("_");
    if (dev.id.model !== model) { dev.link.close(); throw fail("model", `the device is ${dev.id.text}, the package is for ${product}`); }
    if (dev.id.open) await this.arm(dev, image, product, sha256);
    try { return await this.stages(dev, image, product, step); } finally { this.unwatch(); }
  }

  async stages(dev, image, product, step) {
    this.watch();
    step("start", dev.id.text);
    dev.link.send(UPGRADE);
    await sleep(2000);
    const s1 = await this.serve(dev.link, image, 0xE0000000, 8000, (n, b) => step("verify", n, b));
    dev.link.close();
    if (!s1.finished) throw fail(s1.lost ? "lost" : "stopped", `the device ${s1.lost ? "was disconnected" : "stopped"} after ${s1.served} requests: nothing was written`);
    step("loader");
    await sleep(3000);
    const ota = await this.waitFor(IS_OTA, 30000);
    if (!ota) throw fail("noloader", "the update loader did not appear. Replug the USB cable and press Install again: the device stays in update mode until it is finished.");
    const s2 = await this.write(ota, image, step);
    if (!s2.finished) throw fail(s2.lost ? "lost" : "stopped", `the loader ${s2.lost ? "was disconnected" : "stopped"} after ${s2.served} requests. Replug and press Install again to resume.`);
    step("reboot");
    await sleep(3000);
    const back = await this.waitFor((id) => !IS_OTA(id), 40000);
    if (!back) throw fail("noreturn", "the device did not come back: power-cycle it");
    await this.settle(back, product);
    if (!sameId(back.id.text, product)) throw fail("mismatch", `installed, but the device reports ${back.id.text}`, back.id.text);
    step("done", back.id.text);
    return back.id.text;
  }

  // m-bootloader (github.com/jvitkauskas/m-bootloader, MIT) after an install: the running firmware (product)
  // stages the package's installer (no flash.bin: any well-made writer, felucca-bsp chip/ota.c) and resets; the bootloader
  // runs it, it rewrites the boot area [0, 0x4000) only and restarts into the firmware. It never talks to us:
  // we wait for the firmware to come back. A firmware that does not know it refuses it, and nothing is written.
  async installBoot(image, product, onStep) {
    this.watch();
    try { return await this.bootStages(image, product, onStep || (() => {})); } finally { this.unwatch(); }
  }

  async bootStages(image, product, step) {
    const dev = await this.waitFor((id) => !IS_OTA(id) && id.text === product, 40000);
    if (!dev) throw fail("noreturn", "the device did not come back: power-cycle it");
    step("bootstart");
    dev.link.send(UPGRADE);
    await sleep(2000);
    const s = await this.serve(dev.link, image, 0xE0000000, 8000);
    dev.link.close();
    if (!s.finished) throw fail(s.lost ? "lost" : "bootrefused", `m-bootloader: the device stopped after ${s.served} requests: nothing was written`);
    step("bootwrite");
    await sleep(3000);
    const back = await this.waitFor((id) => !IS_OTA(id), 40000);
    if (!back) throw fail("noreturn", "the device did not come back: power-cycle it");
    back.link.close();
    step("bootdone", back.id.text);
    return back.id.text;
  }

  // M-VAVE's Open firmware: allow the update of M-VAVE's own firmware (sha256: the package file's, hex)
  async arm(dev, image, product, sha256) {
    if (!IS_STOCK(product) || !/^[0-9a-f]{64}$/.test(sha256 || "")) {
      dev.link.close();
      throw fail("open", `This FM-1 runs M-VAVE's ${dev.id.text} firmware. Put the stock firmware back first ("Back to the stock firmware"), then install this.`, dev.id.text);
    }
    const cap = await query(dev.link, 49);
    if (!cap || cap.length !== 47 || String.fromCharCode(...cap.slice(0, 4)) !== "FMC1" || cap[6] !== 0) {
      dev.link.close();
      throw fail("stopped", `${dev.id.text} did not accept the update: nothing was written`);
    }
    const n = image.length;
    const tag = sha256.match(/../g).map((h) => parseInt(h, 16));
    const ack = await query(dev.link, 50, [1, cap[5], n & 0xFF, (n >>> 8) & 0xFF, (n >>> 16) & 0xFF, (n >>> 24) & 0xFF, ...tag]);
    if (!ack || ack.length !== 1 || ack[0] !== 0) {
      dev.link.close();
      throw fail("stopped", `${dev.id.text} refused the package: nothing was written`);
    }
  }

  // the resource region after an install (resPayload's file): once the FM-1 runs product, RES_REQ, then its reads
  // answered -> 0 written (or there already), else the FM-1's code (device/res.c: 2 transfer, 7 erase, 8 write,
  // 10 playing, 20 another build's, 21 the store's move not done, 22 the check). Throws noreturn, lost, stopped, badreq
  async installRes(region, product, onProgress) {
    const { payload, crc } = resPayload(region);
    const dev = await this.waitFor((id) => !IS_OTA(id) && id.text === product, 40000);
    if (!dev) throw fail("noreturn", "the device did not come back: power-cycle it");
    const { link } = dev;
    try {
      link.drain();
      link.send(frame(RES_REQ, [...le32(payload.length), ...le32(crc)]));
      let last = Date.now(), idle = 10000;                /* (the first read after the region's erase) */
      for (;;) {
        const pkt = await link.read(500);
        if (!pkt) {
          if (link.lost) throw fail("lost", "the device was disconnected");
          if (Date.now() - last > idle) throw fail("stopped", "the device stopped asking for the resources");
          continue;
        }
        const r = parseRequest(pkt);
        if (!r) continue;
        last = Date.now(); idle = 10000;
        const top = (r.addr & 0xFF000000) >>> 0;
        if (top === RES_OK || top === RES_FAIL) {
          link.send(response(r.addr, [...new TextEncoder().encode("success"), 0], r.fl));
          return top === RES_OK ? 0 : (r.addr & 0xFFFF) || 99;
        }
        if (r.len > MAXDATA || r.addr + r.len > payload.length) throw fail("badreq", `bad request ${r.addr.toString(16)}+${r.len}`);
        if (!link.send(response(r.addr, Array.from(payload.subarray(r.addr, r.addr + r.len)), r.fl))) throw fail("lost", "the device was disconnected");
        if (onProgress) onProgress(((r.addr + r.len) * 100) / payload.length);
      }
    } finally { link.close(); }
  }

  // step 2 with the loader found by find()/waitFor(): the fast install when the loader answers its hello (not with
  // this.classic, nor for a package without a Felucca loader), else the classic one. step("write", served, bytes) as
  // before; in the fast install step("write", served, bytes, pct) with pct the share of the app area compared or
  // written (0..99, never back), and step("mode", "fast" | "classic") first
  async write(ota, image, step) {
    const fast = !this.classic && hasLoader(image) && await fastHello(ota.link);
    step("mode", fast ? "fast" : "classic");
    let pct = 0, off = null, n = 0;
    const show = (p, served, bytes) => { if (p > pct) { pct = p; step("write", served, bytes, pct); } };
    const onRead = (served, bytes, addr, len) => {
      if (addr >= TABLE && addr < TABLE_END) { off = addr - TABLE; n = Math.floor(len / 6); }
      else if (off !== null) { if (n && addr >= off) show(Math.min(99, Math.floor(((Math.floor((addr - off) / FAST_CHUNK) + 1) * 100) / n)), served, bytes); }
      else step("write", served, bytes);
    };
    const onCheck = (k, total) => { if (total) show(Math.min(99, Math.floor((k * 100) / total)), 0, 0); };
    ota.link.send(UPGRADE);
    await sleep(fast ? 50 : 2000);
    const s2 = await this.serve(ota.link, image, 0xF0000000, 180000, onRead, { loader: true, fast, onCheck });
    ota.link.close();
    return s2;
  }

  // resume: the device is already in update mode (loader) -> true when the write finished. With the product, a loader of
  // M-VAVE's own firmware is refused unless the product is M-VAVE's too (foreign), and the
  // FM-1 has to come back running it (as at the end of install)
  async resume(image, onStep, product) {
    const step = onStep || (() => {});
    const ota = await this.find(IS_OTA);
    if (!ota) return false;
    if (product && !IS_STOCK(product) && IS_MVAVE_LOADER(ota.id)) {
      ota.link.close();
      throw fail("foreign", `the FM-1 is in the update mode of M-VAVE's own firmware (${ota.id.text}) and this package is not for it: nothing was written`, ota.id.text);
    }
    this.watch();
    try {
      if (!(await this.write(ota, image, step)).finished) return false;
      if (product) {
        step("reboot");
        await sleep(3000);
        const back = await this.waitFor((id) => !IS_OTA(id), 40000);
        if (!back) throw fail("noreturn", "the device did not come back: power-cycle it");
        await this.settle(back, product);
        if (!sameId(back.id.text, product)) throw fail("mismatch", `written, but the device reports ${back.id.text}`, back.id.text);
        step("done", back.id.text);
      }
      return true;
    } finally { this.unwatch(); }
  }
}

/* ------------------------------------------------ l'installation, dans la page --- */
const $ = (i) => document.getElementById(i), FW = JSON.parse($("data").textContent);
/* la langue de la page */
const EN = document.documentElement.lang === "en", L = (fr, en) => (EN ? en : fr);
const SAY = EN ? {
  start: "FM-1 found.", verify: "Checking the firmware.", loader: "The FM-1 is switching to update mode.",
  write: "Writing. Don't unplug the cable or turn off the FM-1.", reboot: "The FM-1 is restarting.",
  stopped: "The install stopped partway. Plug the USB cable back in and try again.",
  denied: "The browser isn't allowed to use MIDI. Allow MIDI to the left of the site's address, then try again.",
  notfound: "FM-1 not found. Check that it's on and that the cable carries data, then close any software and tabs using MIDI.",
  model: "The connected device isn't an FM-1.", lost: "The USB connection dropped. Plug the FM-1 back in and try again.",
  noloader: "Can't find the FM-1 in update mode. Plug the cable back in and try again: it stays in that mode until the update is done.",
  noreturn: "The FM-1 didn't come back. Turn it off and on again.",
  mismatch: "Writing is done, but the FM-1 reports another version: ",
  badpkg: "The firmware file is damaged. Reload the page.",
  open: "Your FM-1 is running M-VAVE's Open firmware. First put the original firmware back from this page, then install this one.",
  foreign: "The FM-1 is waiting for an M-VAVE update. Nothing was written: finish it with M-VAVE's tool, or put the original firmware back from this page. The FM-1's answer: ",
} : {
  start: "Le FM-1 est trouvé.", verify: "Vérification du firmware.", loader: "Le FM-1 passe en mode mise à jour.",
  write: "Écriture en cours. Ne débranche pas le câble et n'éteins pas le FM-1.", reboot: "Le FM-1 redémarre.",
  stopped: "L'installation s'est arrêtée en route. Rebranche le câble USB et réessaie.",
  denied: "Le navigateur n'a pas l'autorisation MIDI. Autorise le MIDI à gauche de l'adresse du site, puis réessaie.",
  notfound: "FM-1 introuvable. Vérifie qu'il est allumé et que le câble transmet les données, puis ferme les logiciels et onglets qui utilisent le MIDI.",
  model: "L'appareil branché n'est pas un FM-1.", lost: "La connexion USB est coupée. Rebranche le FM-1 et réessaie.",
  noloader: "Le FM-1 en mode mise à jour est introuvable. Rebranche le câble et réessaie : il reste dans ce mode jusqu'à la fin.",
  noreturn: "Le FM-1 n'est pas revenu. Éteins-le et rallume-le.",
  mismatch: "L'écriture est finie, mais le FM-1 annonce une autre version : ",
  badpkg: "Le fichier du firmware est abîmé. Recharge la page.",
  open: "Ton FM-1 tourne sur le firmware Open de M-VAVE. Remets d'abord le firmware d'origine depuis cette page, puis installe celui-ci.",
  foreign: "Le FM-1 attend une mise à jour de M-VAVE. Rien n'a été écrit : termine-la avec l'outil de M-VAVE, ou remets le firmware d'origine depuis cette page. Réponse du FM-1 : ",
};
let job = null, writing = false, again = null;
const PICKED = "fm1-ports";
let picked = [];
try { picked = JSON.parse(localStorage.getItem(PICKED) || "[]").filter((x) => typeof x === "string"); } catch (_) { /* aucun */ }
const keep = (names) => {
  const add = [...names].filter((n) => !picked.includes(n));
  if (!add.length) return;
  picked.push(...add);
  try { localStorage.setItem(PICKED, JSON.stringify(picked)); } catch (_) { /* jusqu'à la fermeture */ }
};
const updater = (midi) => { const up = new Updater(midi, (t) => console.info(t)); picked.forEach((n) => up.allow(n)); return up; };

const room = () => { document.body.classList.toggle("docked", !$("dock").hidden); document.body.style.setProperty("--dock", $("dock").offsetHeight + "px"); };
const text = (t, bad) => { if ($("dt").textContent !== t) $("dt").textContent = t; $("dt").classList.toggle("bad", !!bad); room(); };
const bar = (p) => {
  $("dbar").hidden = p == null;
  if (p == null) return;
  p = Math.max(0, Math.min(100, p));
  $("dbar").style.setProperty("--p", p + "%"); $("dbar").setAttribute("aria-valuenow", Math.round(p)); $("dn").textContent = Math.round(p) + L(" %", "%");
};
/* no: le bouton de gauche, yes: celui de droite (null: caché) */
const buttons = (no, yes) => { $("dno").hidden = !no; $("dno").textContent = no || ""; $("dgo").hidden = !yes; $("dgo").textContent = yes || ""; $("dgo").classList.toggle("main", yes !== L("Copier le lien", "Copy the link")); };
const lock = (on) => { writing = on; document.querySelectorAll("[data-install],#stockfile").forEach((b) => { b.disabled = on; }); };
addEventListener("beforeunload", (e) => { if (writing) { e.preventDefault(); e.returnValue = ""; } });
addEventListener("resize", room);

function open(j) {
  if (writing) return;
  job = j; again = null;
  $("dock").hidden = false; $("dports").hidden = true; bar(null);
  $("dh").textContent = j.title;
  if (!navigator.requestMIDIAccess) {
    $("dc").hidden = true; buttons(L("Fermer", "Close"), L("Copier le lien", "Copy the link"));
    again = () => { const u = location.origin + location.pathname + (j.id ? "#" + j.id : ""); navigator.clipboard.writeText(u).then(() => text(L("Lien copié : ", "Link copied: ") + u), () => text(u)); };
    text(L("L'installation se fait sur un ordinateur, avec Chrome ou Edge et le FM-1 branché en USB. Ouvre cette page là-bas.", "You install from a computer, with Chrome or Edge and the FM-1 plugged in over USB. Open this page there."));
  } else {
    $("dc").hidden = false; $("dok").checked = false; buttons(L("Annuler", "Cancel"), L("Installer", "Install")); $("dgo").disabled = true;
    text(L("Branche le FM-1 en USB et allume-le. L'installation peut prendre quelques minutes, et ce que tu as enregistré dessus peut être effacé.", "Plug the FM-1 in over USB and turn it on. Installing can take a few minutes, and what you saved on it may be erased."));
  }
  if ($("dgo").textContent !== L("Installer", "Install")) $("dgo").disabled = false;
  $("dh").focus({ preventScroll: true });
}
const close = () => { if (writing) return; $("dock").hidden = true; job = again = null; room(); };
function failed(t, midi) {
  bar(null); text(t, true); buttons(L("Fermer", "Close"), L("Réessayer", "Try again")); $("dgo").disabled = false; again = run;
  if (midi) ports(midi);
}

async function run() {
  const j = job;
  again = null; $("dc").hidden = true; $("dports").hidden = true; buttons(null, null); bar(0);
  lock(true);
  text(L("Quand le navigateur demande l'accès au MIDI, accepte.", "When the browser asks for MIDI access, accept."));
  let midi = null, up = null;
  try {
    try { midi = await navigator.requestMIDIAccess({ sysex: true }); } catch (_) { failed(SAY.denied); return; }
    text(L("Recherche du FM-1.", "Looking for the FM-1."));
    let img = j.image;
    if (!img) {
      const r = await fetch(j.pkg, { cache: "no-cache" });
      if (!r.ok) throw new Error(L("le fichier du firmware n'a pas pu être chargé (", "the firmware file could not be loaded (") + r.status + ")");
      const raw = new Uint8Array(await r.arrayBuffer());
      try { if (productOf(raw) !== j.product) throw 0; img = logicalImage(raw); checkUfw(img); } catch (_) { throw fail("badpkg", ""); }
    }
    up = updater(midi);
    /* la barre : les octets que l'appareil lit, sur ce qu'il doit lire (le calcul de l'installeur de fm1-base) */
    const ent = ufwEntries(img), fl = ent[0], ldr = ent[100], CHECK = 0x800 + (ldr ? ldr.len - 0x20 : 0);
    const WRITE = fl && fl.len > 0x4000 && fl.len <= 0x100000 ? 0x420 + fl.len + (fl.len - 0x4000) : img.length, total = CHECK + WRITE;
    const step = (k, a, b, pct) => {
      if (k === "verify") bar((Math.min(b, CHECK) / total) * 100);
      if (k === "write") bar(Math.min(99, ((CHECK + (pct == null ? b : (pct / 100) * WRITE)) / total) * 100));
      if (SAY[k]) text(SAY[k]);
    };
    const ota = await up.find((id) => /^ota-/i.test(id.model));
    let ok = true;
    if (ota) { ota.link.close(); ok = await up.resume(img, step, j.product); }
    else await up.install(img, j.product, step, j.sha256);
    if (!ok) { failed(SAY.stopped); return; }
    finished(j);
  } catch (e) {
    console.error(e);
    if (j.stock && e && e.code === "mismatch") finished(j);          /* l'original se nomme à sa façon */
    else if (e && SAY[e.code]) failed(SAY[e.code] + (/: $/.test(SAY[e.code]) ? e.detail || "" : ""), e.code === "notfound" ? midi : null);
    else failed(L("Erreur : ", "Error: ") + (e && e.message || e));
  } finally { if (up) keep(up.answered); lock(false); }
}
/* le compteur d'installations : une installation réussie télécharge un petit fichier de la release « compteur »,
   et GitHub compte ses téléchargements. Ni cookie ni identifiant. Seulement sur le vrai site, jamais pour l'original.
   Lire les chiffres : https://api.github.com/repos/ryve-music/ryve-music.github.io/releases/tags/compteur (download_count) */
function count(j) {
  if (!j.id || j.stock || location.hostname !== "ryve-music.github.io") return;
  fetch("https://github.com/ryve-music/ryve-music.github.io/releases/download/compteur/" + j.id + ".txt",
    { mode: "no-cors", cache: "no-store", credentials: "omit", referrerPolicy: "no-referrer" }).catch(() => {});
}
function finished(j) {
  count(j);
  bar(100); $("dh").textContent = j.done; text(j.first); buttons(L("Fermer", "Close"), null);
}
/* introuvable : les ports au nom inhabituel, à essayer à la main */
function ports(midi) {
  const up = updater(midi), names = up.ports().filter((n) => !up.askable(n));
  if (!names.length) return;
  const p = document.createElement("p"); p.textContent = L("Ton FM-1 porte peut-être un autre nom sur cet ordinateur. Si tu le reconnais, choisis-le :", "Your FM-1 may have another name on this computer. If you recognize it, pick it:");
  $("dports").replaceChildren(p, ...names.map((n) => {
    const b = document.createElement("button"); b.type = "button"; b.className = "b"; b.textContent = n;
    b.addEventListener("click", async () => {
      b.disabled = true; let id = null;
      try { id = await updater(midi).probe(n); } catch (_) { /* pas de réponse */ }
      if (id) { keep([n]); run(); } else { b.disabled = false; p.textContent = L("Pas de FM-1 sur « " + n + " ».", "No FM-1 on “" + n + "”."); }
    });
    return b;
  }));
  $("dports").hidden = false; room();
}

$("dok").addEventListener("change", () => { $("dgo").disabled = !$("dok").checked; });
$("dno").addEventListener("click", close);
$("dgo").addEventListener("click", () => (again || run)());
document.querySelectorAll("[data-install]").forEach((b) => b.addEventListener("click", () => {
  const f = FW.find((x) => x.id === b.dataset.install);
  open({ id: f.id, pkg: f.pkg, product: f.product, title: L("Installer ", "Install ") + f.name, done: f.name + L(" est installé", " is installed"), first: f.first + L(" Sur l'ordinateur, le FM-1 s'appelle maintenant ", " On the computer, the FM-1 is now called ") + f.usb + "." });
}));
$("stockfile").addEventListener("change", async (e) => {
  const file = e.target.files[0]; e.target.value = "";
  if (!file || writing) return;
  let why = L("Ce n'est pas le firmware d'origine du FM-1. Reprends le fichier du lien.", "This isn't the FM-1's original firmware. Use the file from the link.");
  try {
    const raw = new Uint8Array(await file.arrayBuffer()), sha256 = await sha256hex(raw), product = productOf(raw);
    if (IS_STOCK(product)) {
      why = L("Ce fichier est abîmé ou modifié. Télécharge-le à nouveau.", "This file is damaged or modified. Download it again.");
      const image = logicalImage(raw); checkUfw(image); stockChecksum(product, raw.length, sha256);
      open({ image, product, sha256, stock: true, title: L("Remettre le firmware d'origine", "Put the original firmware back"), done: L("Le firmware d'origine est de retour", "The original firmware is back"), first: L("Ton FM-1 a redémarré sur le firmware de M-VAVE.", "Your FM-1 restarted on M-VAVE's firmware.") });
      return;
    }
  } catch (_) { /* why */ }
  open({ title: L("Remettre le firmware d'origine", "Put the original firmware back") }); $("dc").hidden = true; text(why, true); buttons(L("Fermer", "Close"), null);
});
