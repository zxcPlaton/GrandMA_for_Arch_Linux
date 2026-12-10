'use strict';
// Read-only, version-pinned follow-up to the recovered CRT/WinMain chain.
// This neither loads an image for execution nor converts/patches vendor code.
const fs = require('node:fs');
const crypto = require('node:crypto');
const {inspect} = require('./inspect-pe.cjs');
const expectedHash = '06cd8332f58494bde0e56e2b097993a4ca3cdf02edc0e7acb9607d5cce648924';

function report(file) {
  const b = fs.readFileSync(file);
  const hash = crypto.createHash('sha256').update(b).digest('hex');
  if (hash !== expectedHash) throw new Error('Unsupported executable: address assumptions are version-pinned');
  const pe = inspect(file);
  const opt = b.readUInt32LE(60) + 24;
  const base = b.readBigUInt64LE(opt + 24);
  const directory = i => ({rva:b.readUInt32LE(opt + 112 + i * 8), size:b.readUInt32LE(opt + 116 + i * 8)});
  const section = (rva, size) => {
    const s = pe.sections.find(s => rva >= s.rva && rva - s.rva + size <= s.virtualSize);
    if (!s) throw new Error('Unmapped virtual range: ' + rva.toString(16) + '+' + size);
    return s;
  };
  const virtualBytes = (rva, size) => {
    const s = section(rva, size), within = rva - s.rva;
    const out = Buffer.alloc(size);
    const backed = Math.max(0, Math.min(size, s.rawSize - within));
    if (backed) b.copy(out, 0, s.offset + within, s.offset + within + backed);
    return out;
  };
  const rawOffset = (rva, size = 1) => {
    const s = section(rva, size), within = rva - s.rva;
    if (within + size > s.rawSize) throw new Error('Expected file-backed bytes at ' + rva.toString(16));
    return s.offset + within;
  };
  const ascii = rva => {
    const a = rawOffset(rva), s = section(rva, 1);
    const end = b.indexOf(0, a);
    if (end < a || end >= s.offset + s.rawSize) throw new Error('Unterminated import string');
    return b.toString('ascii', a, end);
  };
  const iat = new Map(), imp = directory(1);
  for (let rva = imp.rva; rva + 20 <= imp.rva + imp.size; rva += 20) {
    const a = rawOffset(rva, 20), name = b.readUInt32LE(a + 12);
    if (!name) break;
    const dll = ascii(name), first = b.readUInt32LE(a + 16);
    const original = b.readUInt32LE(a) || first;
    for (let i = 0; i < 65536; ++i) {
      const v = virtualBytes(original + i * 8, 8).readBigUInt64LE();
      if (!v) break;
      const symbol = v >> 63n ? 'ordinal:' + (v & 65535n) : ascii(Number(v) + 2);
      iat.set(Number(base) + first + i * 8, dll + '!' + symbol);
      if (i === 65535) throw new Error('Import thunk limit exceeded');
    }
  }
  const candidates = [];
  for (const s of pe.sections.filter(s => s.name === '.text')) {
    for (let a = s.offset; a + 6 <= s.offset + Math.min(s.rawSize, s.virtualSize); ++a) {
      if (b[a] !== 255 || (b[a + 1] !== 21 && b[a + 1] !== 37)) continue;
      const address = Number(base) + s.rva + a - s.offset;
      const target = iat.get(address + 6 + b.readInt32LE(a + 2));
      if (target && /VirtualProtect|LoadLibrary|GetProcAddress/.test(target)) {
        candidates.push({address:address.toString(16), opcode:b[a + 1] === 21 ? 'call' : 'jmp', target});
      }
    }
  }
  const initializerRange = (begin, end) => {
    const entries = [];
    for (let r = begin; r < end; r += 8) {
      const v = virtualBytes(r, 8).readBigUInt64LE();
      if (v) entries.push({slot:(base + BigInt(r)).toString(16), address:v.toString(16), section:section(Number(v - base), 1).name});
    }
    return {begin:(base + BigInt(begin)).toString(16), end:(base + BigInt(end)).toString(16), slots:(end-begin)/8,
      nonzero:entries.length, first:entries.slice(0, 12), last:entries.slice(-12), ctext:entries.filter(e => e.section === '.ctext')};
  };
  const dynamicTLS = [0x141aebac0, 0x141aebac8].map(address => {
    const rva = address - Number(base), s = section(rva, 8);
    return {address:address.toString(16), storage:rva-s.rva+8 <= s.rawSize ? 'file' : 'zero-fill',
      initialValue:virtualBytes(rva, 8).readBigUInt64LE().toString(16)};
  });
  const preparedSectionNames = [0xe37604, 0xe375fc, 0xe375e8, 0xe375e0].map(ascii);
  const checkedSection = pe.sections.find(s => s.name === preparedSectionNames[0]);
  if (!checkedSection) throw new Error('Missing integrity source section');
  const actual = crypto.createHash('sha256').update(b.subarray(checkedSection.offset, checkedSection.offset + checkedSection.rawSize)).digest('hex');
  const expected = virtualBytes(0x13a9030, 32).toString('hex');
  return {file:pe.file, sha256:hash, imageBase:base.toString(16), dynamicTLS,
    preparation:{sectionNames:preparedSectionNames, integrity:{section:checkedSection.name, actual, expected, matches:actual===expected}},
    initializers:{c:initializerRange(0xc1af48, 0xc1af68), cpp:initializerRange(0xc154d0, 0xc1af40)},
    ctext:pe.sections.filter(s => s.name === '.ctext' || s.name === '.cdata').map(s => ({...s,
      firstBytes:b.subarray(s.offset, s.offset + Math.min(s.rawSize, 32)).toString('hex')})),
    candidateImportReferences:candidates,
    limitations:['Only version-pinned on-disk state; initializers may modify it.',
      'Byte-pattern candidates are not verified instruction boundaries or a complete call graph.',
      'Section names and failed decompilation alone do not establish encryption, protection, or bypass requirements.',
      'No application/native execution, initialized engine state, ELF feasibility, or functionality verified.']};
}
if (require.main === module) {
  if (process.argv.length !== 3) throw new Error('Usage: node native-startup-boundary.cjs <original-executable>');
  process.stdout.write(JSON.stringify(report(process.argv[2]), null, 2) + '\n');
}
module.exports = {report};
