'use strict';
// Read-only PE inventory. Does not load or execute the inspected image.
const fs = require('node:fs');
const crypto = require('node:crypto');
const path = require('node:path');
function inspect(file) {
  const b = fs.readFileSync(file);
  const u16 = p => b.readUInt16LE(p), u32 = p => b.readUInt32LE(p);
  const str = p => { const end = b.indexOf(0, p); return b.toString('ascii', p, end < 0 ? b.length : end); };
  if (b.toString('ascii', 0, 2) !== 'MZ') throw Error('Not MZ: ' + file);
  const pe = u32(0x3c);
  if (b.toString('ascii', pe, pe + 4) !== 'PE\0\0') throw Error('Not PE: ' + file);
  const opt = pe + 24, magic = u16(opt), plus = magic === 0x20b;
  if (magic !== 0x10b && !plus) throw Error('Unsupported optional header');
  const table = opt + u16(pe + 20), sections = [];
  for (let i = 0; i < u16(pe + 6); i++) {
    const p = table + 40 * i;
    sections.push({name:b.toString('ascii',p,p+8).replace(/\0.*$/s,''), virtualSize:u32(p+8),rva:u32(p+12),rawSize:u32(p+16),offset:u32(p+20),characteristics:u32(p+36)});
  }
  const off = rva => {
    if (rva < u32(opt+60)) return rva;
    const s = sections.find(s => rva >= s.rva && rva-s.rva < s.rawSize);
    if (!s) throw Error('Unmapped RVA: ' + rva.toString(16));
    return s.offset+rva-s.rva;
  };
  const dd = opt + (plus ? 112 : 96);
  const count = u32(opt + (plus ? 108 : 92));
  const directory = i => i < count ? {rva:u32(dd+i*8),size:u32(dd+i*8+4)} : {rva:0,size:0};
  const imports = [];
  const imp = directory(1);
  if (imp.rva) {
    let p = off(imp.rva);
    for (let n=0;n<4096 && u32(p+12);n++,p+=20) {
      const dll = str(off(u32(p+12))), names = [];
      let q = off(u32(p)||u32(p+16));
      for(let j=0;j<65536;j++,q+=plus?8:4) {
        const v=plus?b.readBigUInt64LE(q):BigInt(u32(q));
        if(!v) break;
        const flag=plus?0x8000000000000000n:0x80000000n;
        names.push(v&flag?'ordinal:'+Number(v&0xffffn):str(off(Number(v))+2));
      }
      imports.push({dll,symbols:names});
    }
  }
  const exports = [], exp = directory(0);
  if(exp.rva) {
    const p=off(exp.rva), number=u32(p+24), names=off(u32(p+32));
    for(let i=0;i<number;i++) exports.push(str(off(u32(names+i*4))));
  }
  const matches = [];
  const re = /[\x20-\x7e]{8,}/g;
  const ascii = b.toString('latin1');
  for(const m of ascii.matchAll(re)) {
    if(/(?:\.pdb\b|\.cpp\b|\.cxx\b|\.h\b|Direct3D|OpenGL|Art.?Net|sACN|libusb|Lua [0-9]|GCC:|Microsoft Visual C)/i.test(m[0])) {
      matches.push({offset:m.index,text:m[0].slice(0,500)});
      if(matches.length>=200) break;
    }
  }
  return {file:path.resolve(file),bytes:b.length,sha256:crypto.createHash('sha256').update(b).digest('hex'),machine:'0x'+u16(pe+4).toString(16),format:plus?'PE32+':'PE32',entryRva:u32(opt+16),subsystem:u16(opt+68),sections,imports,exports,directories:{resources:directory(2),debug:directory(6),tls:directory(9),delayImports:directory(13),clr:directory(14)},selectedAsciiStrings:matches,limitations:['Static PE metadata only; no decompilation or execution.','Selected ASCII strings capped at 200; strings are leads, not proof of behavior.','Delay-load imports and UTF-16 strings are not decoded.']};
}
if(require.main===module) console.log(JSON.stringify(process.argv.slice(2).map(inspect),null,2));
module.exports={inspect};
