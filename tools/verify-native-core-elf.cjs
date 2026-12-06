'use strict';
// Verify linked vendor sections against frozen source plus explicitly allowed patches.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),assert=require('node:assert/strict');
const {inspect}=require('./inspect-pe.cjs');
function verify(directory,binary){
 const manifest=JSON.parse(fs.readFileSync(path.join(directory,'manifest.json'),'utf8'));
 const sourceFile=path.join(directory,'original-bytes.bin'),source=fs.readFileSync(sourceFile),prepared=fs.readFileSync(path.join(directory,'prepared-ctext.bin'));
 const hash=b=>crypto.createHash('sha256').update(b).digest('hex');
 assert.equal(hash(source),'06cd8332f58494bde0e56e2b097993a4ca3cdf02edc0e7acb9607d5cce648924');assert.equal(hash(prepared),manifest.preparedSHA256);
 const pe=inspect(sourceFile),elf=fs.readFileSync(binary);assert.equal(elf.subarray(0,4).toString('hex'),'7f454c46');assert.equal(elf.readUInt16LE(16),2);
 const shoff=Number(elf.readBigUInt64LE(40)),shsize=elf.readUInt16LE(58),count=elf.readUInt16LE(60),stringsIndex=elf.readUInt16LE(62);
 const sections=[];for(let i=0;i<count;++i){const o=shoff+i*shsize;sections.push({nameOffset:elf.readUInt32LE(o),type:elf.readUInt32LE(o+4),address:Number(elf.readBigUInt64LE(o+16)),offset:Number(elf.readBigUInt64LE(o+24)),size:Number(elf.readBigUInt64LE(o+32)),link:elf.readUInt32LE(o+40),entrySize:Number(elf.readBigUInt64LE(o+56))});}
 const names=sections[stringsIndex];const ascii=(buffer,o)=>buffer.toString('utf8',o,buffer.indexOf(0,o));
 for(const s of sections)s.name=ascii(elf,names.offset+s.nameOffset);
 const symbols=new Map();for(const s of sections.filter(s=>s.type===2)){const strings=sections[s.link];for(let o=s.offset;o<s.offset+s.size;o+=s.entrySize)symbols.set(ascii(elf,strings.offset+elf.readUInt32LE(o)),Number(elf.readBigUInt64LE(o+8)));}
 const symbol=n=>{assert(symbols.has(n),'missing symbol '+n);return symbols.get(n);};
 const at=r=>{const s=pe.sections.find(s=>r>=s.rva&&r-s.rva<s.rawSize);assert(s);return s.offset+r-s.rva;};
 const opt=source.readUInt32LE(60)+24,imports=[];for(let o=at(source.readUInt32LE(opt+120));source.readUInt32LE(o+12);o+=20){const original=source.readUInt32LE(o)||source.readUInt32LE(o+16),first=source.readUInt32LE(o+16);for(let i=0;source.readBigUInt64LE(at(original)+i*8);++i)imports.push({id:imports.length,rva:first+i*8});}
 const bindings=new Map(manifest.nativeBindings.map(x=>[x.id,x.binding]));
 const targets=new Map([[0x140b58eec,'probe_guard_header_bridge'],[0x140b58e8c,'probe_guard_footer_bridge'],[0x140b58e5c,'probe_guard_abort_bridge']]);
 for(let i=0;i<pe.sections.length;++i){
  const original=pe.sections[i],section=sections.find(s=>s.name==='.probe_original_'+i);assert(section);assert.equal(section.address,0x140000000+original.rva);assert.equal(section.size,original.rawSize);
  const expected=Buffer.from(original.name==='.ctext'?prepared:source.subarray(original.offset,original.offset+original.rawSize));
  for(const item of imports.filter(x=>x.rva>=original.rva&&x.rva<original.rva+original.rawSize))expected.writeBigUInt64LE(BigInt(symbol(bindings.get(item.id)||'probe_unresolved_'+item.id)),item.rva-original.rva);
  for(const patch of (manifest.compilerTls?.patches||[]).filter(x=>x.rva>=original.rva&&x.rva<original.rva+original.rawSize)){
   const pos=patch.rva-original.rva;assert.equal(expected.subarray(pos,pos+patch.length).toString('hex'),patch.expected);
   if(patch.length===5){const oldTarget=0x140000000+patch.rva+5+expected.readInt32LE(pos+1);assert(targets.has(oldTarget));expected.writeInt32LE(symbol(targets.get(oldTarget))-(0x140000000+patch.rva+5),pos+1);}
   else{
    assert.equal(patch.rva,0x2cf43a);assert.equal(patch.length,20);
    const fixture=symbol('probe_epoch_instruction_test')+4,container=sections.find(s=>s.type!==8&&fixture>=s.address&&fixture+20<=s.address+s.size);assert(container);
    elf.copy(expected,pos,container.offset+fixture-container.address,container.offset+fixture-container.address+20);
    assert.equal(expected.subarray(pos,pos+4).toString('hex'),'648b0425');
   }
  }
  assert(expected.equals(elf.subarray(section.offset,section.offset+section.size)),'unapproved bytes in '+section.name);
  if(original.virtualSize>original.rawSize){const zero=sections.find(s=>s.name===section.name+'_zero');assert(zero&&zero.type===8);assert.equal(zero.size,original.virtualSize-original.rawSize);}
 }
 const phoff=Number(elf.readBigUInt64LE(32)),phsize=elf.readUInt16LE(54),phcount=elf.readUInt16LE(56);let tls=false;
 for(let i=0;i<phcount;++i){const o=phoff+i*phsize,type=elf.readUInt32LE(o),flags=elf.readUInt32LE(o+4);if(type===1)assert.notEqual(flags&3,3,'RWX mapping');if(type===7)tls=true;}
 if(manifest.compilerTls)assert(tls,'missing PT_TLS');
 return {verified:true,elfSHA256:hash(elf),vendorSections:pe.sections.length,imports:imports.length,compilerPatches:manifest.compilerTls?.patches.length||0,realElfTLS:tls,unchangedOutsideDeclaredPatches:true,noRWX:true,scope:'Linked bytes and ELF structure; not full C++ unwind or app compatibility.'};
}
if(require.main===module)console.log(JSON.stringify(verify(process.argv[2],process.argv[3]),null,2));
module.exports={verify};
