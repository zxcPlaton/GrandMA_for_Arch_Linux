'use strict';
const {test}=require('node:test');const assert=require('node:assert/strict');
const {planTls}=require('../tools/compiler-tls-retarget.cjs');
function fixture(){
 const b=Buffer.alloc(0xb60000),pe={sections:[{rva:0x1000,offset:0,rawSize:b.length}]};
 const lines=['TLS_BLOCK 1402cf43a 65488b042558000000ba04000000488b088b040a'];
 const definitions=[['140b58eec',87,'141b6c8e0'],['140b58e8c',87,'141b6c8d4'],['140b58e5c',32,'141b6c8c8']];let index=0;
 for(const [target,count,data]of definitions){
  lines.push(`OTHER_REFERENCE ${target} ${data} DATA`);
  for(let i=0;i<count;++i){const rva=0x10000+16*index++,o=rva-0x1000,address=0x140000000+rva;b[o]=0xe8;b.writeInt32LE(Number.parseInt(target,16)-address-5,o+1);lines.push(`DIRECT ${target} ${address.toString(16)} ${b.subarray(o,o+5).toString('hex')}`);}
 }
 Buffer.from('65488b042558000000ba04000000488b088b040a','hex').copy(b,0x2cf43a-0x1000);
 lines.push('REPORT COMPLETE');return {b,pe,report:lines.join('\n')+'\n'};
}
test('exact known report yields206 calls, one epoch block and ELF relocation',()=>{const f=fixture(),p=planTls(f.b,f.pe,f.report);assert.equal(p.patches.length,207);assert.equal(p.patches.at(-1).length,20);assert(p.assembly.includes('.long probe_thread_epoch@TPOFF'));});
test('reject incomplete report',()=>{const f=fixture();assert.throws(()=>planTls(f.b,f.pe,f.report.replace('REPORT COMPLETE','INCOMPLETE')),/Incomplete/);});
test('reject interior entry',()=>{const f=fixture();assert.throws(()=>planTls(f.b,f.pe,'INTERIOR_REFERENCE x\n'+f.report),/interior/);});
test('reject unknown helper data reference',()=>{const f=fixture();assert.throws(()=>planTls(f.b,f.pe,'OTHER_REFERENCE 140b58eec 140001000 DATA\n'+f.report),/Unknown helper/);});
test('reject changed call bytes',()=>{const f=fixture();f.b[0xf000]=0x90;assert.throws(()=>planTls(f.b,f.pe,f.report),/mismatch/);});
test('reject missing helper call',()=>{const f=fixture();assert.throws(()=>planTls(f.b,f.pe,f.report.replace(/^DIRECT .*\n/m,'')),/call count/);});
test('reject unknown TLS instruction shape',()=>{const f=fixture();f.b[0x2cf43a-0x1000]=0x64;assert.throws(()=>planTls(f.b,f.pe,f.report),/block mismatch/);});
