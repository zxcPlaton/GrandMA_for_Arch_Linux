'use strict';
// Analysis-only reproduction of the existing startup code preparation.
// Does not execute vendor code, patch the installation, alter integrity results,
// decode .cdata, or remove licensing/device checks. Output is vendor-derived,
// local research data: do not redistribute it with the source tools.
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const {report} = require('./native-startup-boundary.cjs');
const {inspect} = require('./inspect-pe.cjs');

const rotateRight = (x, n) => (x >>> n) | (x << (32 - n));
const rotateLeft = (x, n) => (x << n) | (x >>> (32 - n));
const f1 = x => rotateRight(x, 7) ^ rotateRight(x, 18) ^ (x >>> 3);
const f2 = x => rotateRight(x, 17) ^ rotateRight(x, 19) ^ (x >>> 10);

// HC-128 as specified by eSTREAM. Separate public reference-vector tests are
// in tests/hc128_tests.cjs; vendor .ctext must additionally match its stored hash.
function hc128xor(input, key, iv) {
  if (!Buffer.isBuffer(input) || !Buffer.isBuffer(key) || !Buffer.isBuffer(iv)) {
    throw new TypeError('HC-128 expects Buffer inputs');
  }
  if (key.length !== 16 || iv.length !== 16) throw new RangeError('HC-128 needs a 16-byte key and IV');
  const w = new Uint32Array(1280);
  for (let i = 0; i < 8; ++i) w[i] = key.readUInt32LE((i & 3) * 4);
  for (let i = 8; i < 16; ++i) w[i] = iv.readUInt32LE((i & 3) * 4);
  for (let i = 16; i < w.length; ++i) w[i] = f2(w[i-2]) + w[i-7] + f1(w[i-15]) + w[i-16] + i;
  const p = w.slice(256, 768), q = w.slice(768, 1280);
  let counter = 0;
  const step = warmup => {
    const first = counter < 512, a = first ? p : q, b = first ? q : p;
    const rotate = first ? rotateRight : rotateLeft;
    const j = counter & 511;
    a[j] += (rotate(a[(j-3)&511], 10) ^ rotate(a[(j+1)&511], 23)) + rotate(a[(j-10)&511], 8);
    const x = a[(j-12)&511];
    const value = ((b[x&255] + b[((x>>>16)&255)+256]) ^ a[j]) >>> 0;
    if (warmup) a[j] = value;
    counter = (counter + 1) & 1023;
    return value;
  };
  for (let i = 0; i < 1024; ++i) step(true);
  const output = Buffer.alloc(input.length);
  for (let i = 0; i < input.length; i += 4) {
    const word = step(false);
    for (let n = 0; n < 4 && i+n < input.length; ++n) output[i+n] = input[i+n] ^ (word >>> (n*8));
  }
  return output;
}

function decodeStartup(file) {
  const boundary = report(file);
  if (!boundary.preparation.integrity.matches) throw new Error('Original .text integrity check failed');
  const b = fs.readFileSync(file);
  if (crypto.createHash('sha256').update(b).digest('hex') !== boundary.sha256) throw new Error('Source changed during inspection');
  const s = boundary.ctext.find(s => s.name === '.ctext');
  if (!s) throw new Error('Missing .ctext');
  const digest = Buffer.from(boundary.preparation.integrity.actual, 'hex');
  const key = Buffer.alloc(16);
  for (let i = 0; i < 16; ++i) key[i] = digest[i] ^ digest[i+16];
  const plain = hc128xor(b.subarray(s.offset, s.offset+s.rawSize), key, key);
  const hashRva = 0x13a9050; // Original verification slot for .ctext, index 1.
  const hs = inspect(file).sections.find(s => hashRva >= s.rva && hashRva-s.rva+32 <= s.rawSize);
  if (!hs) throw new Error('Missing original .ctext verification hash');
  const expected = b.subarray(hs.offset+hashRva-hs.rva, hs.offset+hashRva-hs.rva+32);
  const actual = crypto.createHash('sha256').update(plain).digest();
  if (!crypto.timingSafeEqual(expected, actual)) throw new Error('Prepared .ctext failed the original SHA-256 check; no output written');
  return {plain, receipt:{sourceSHA256:boundary.sha256, section:s.name, rva:s.rva,
    virtualSize:s.virtualSize, rawBytes:plain.length, preparedSHA256:actual.toString('hex'),
    originalTextIntegrityPassed:true, originalPreparedSectionIntegrityPassed:true,
    vendorCodeExecuted:false, installationModified:false, cdataDecoded:false,
    limitations:['Static startup-analysis artifact only, not a Linux port or proof of engine separation.',
      'Vendor-derived output remains private; no licensing/device checks are patched or evaluated.']}};
}

if (require.main === module) {
  if (process.argv.length !== 4) throw new Error('Usage: node decode-onpc-startup.cjs <original-executable> <private-output.bin>');
  const {plain, receipt} = decodeStartup(process.argv[2]);
  const output = path.resolve(process.argv[3]);
  fs.mkdirSync(path.dirname(output), {recursive:true});
  fs.writeFileSync(output, plain, {flag:'wx', mode:0o600});
  process.stdout.write(JSON.stringify({...receipt, output}, null, 2) + '\n');
}
module.exports = {hc128xor, decodeStartup};
