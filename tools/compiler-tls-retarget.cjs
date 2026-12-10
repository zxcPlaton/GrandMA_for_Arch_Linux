'use strict';
// One proven epoch block plus known direct compiler-helper call sites only.
const targets=new Map([['140b58eec',['probe_guard_header',87]],['140b58e8c',['probe_guard_footer',87]],['140b58e5c',['probe_guard_abort',32]]]);
const expectedBlock='65488b042558000000ba04000000488b088b040a';
function planTls(b,pe,report){
  if(!report.endsWith('REPORT COMPLETE\r\n')&&!report.endsWith('REPORT COMPLETE\n'))throw Error('Incomplete TLS report');
  if(report.includes('INTERIOR_REFERENCE'))throw Error('Unsafe interior entry into TLS block');
  const allowedData=new Set(['140b58eec 141b6c8e0','140b58e8c 141b6c8d4','140b58e5c 141b6c8c8']);
  for(const line of report.split(/\r?\n/).filter(s=>s.startsWith('OTHER_REFERENCE '))){
    const m=/^OTHER_REFERENCE (\w+) (\w+) DATA$/.exec(line);
    if(!m||!allowedData.has(m[1]+' '+m[2]))throw Error('Unknown helper reference: '+line);
  }
  const off=r=>{const s=pe.sections.find(s=>r>=s.rva&&r-s.rva<s.rawSize);if(!s)throw Error('Unbacked patch RVA');return s.offset+r-s.rva;};
  const patches=[],counts=new Map(),seen=new Set();
  for(const line of report.split(/\r?\n/).filter(s=>s.startsWith('DIRECT '))){
    const m=/^DIRECT (\w+) (\w+) ([0-9a-f]{10})$/.exec(line);
    if(!m||!targets.has(m[1]))throw Error('Unknown direct patch');
    const address=Number.parseInt(m[2],16),rva=address-0x140000000,o=off(rva),raw=b.subarray(o,o+5);
    if(raw.toString('hex')!==m[3]||(raw[0]!==0xe8&&raw[0]!==0xe9)||address+5+raw.readInt32LE(1)!==Number.parseInt(m[1],16))throw Error('Call bytes/target mismatch');
    if(seen.has(rva))throw Error('Duplicate call patch');seen.add(rva);
    counts.set(m[1],(counts.get(m[1])||0)+1);
    patches.push({rva,length:5,expected:m[3],assembly:[`.byte 0x${raw[0].toString(16)}`,`.long ${targets.get(m[1])[0]}_bridge - . - 4`]});
  }
  for(const [target,[,count]]of targets)if(counts.get(target)!==count)throw Error('Unexpected helper call count');
  if(!report.includes('TLS_BLOCK 1402cf43a '+expectedBlock)||b.subarray(off(0x2cf43a),off(0x2cf43a)+20).toString('hex')!==expectedBlock)throw Error('TLS block mismatch');
  const epoch=['.byte 0x64,0x8b,0x04,0x25','.long probe_thread_epoch@TPOFF','.byte 0xba,0x04,0x00,0x00,0x00','.fill 7,1,0x90'];
  patches.push({rva:0x2cf43a,length:20,expected:expectedBlock,assembly:epoch});
  const assembly=['.section .probe_compiler_tls_bridges,"ax",@progbits'];
  for(const [name]of targets.values())assembly.push(`${name}_bridge:`,'.byte 0xff,0x25,0,0,0,0',`.quad ${name}`);
  assembly.push('.section .text.probe_epoch_test,"ax",@progbits','.globl probe_epoch_instruction_test','.type probe_epoch_instruction_test,@function','probe_epoch_instruction_test:','stc','pushfq','pop %r8',...epoch,'pushfq','pop %r9','mov %rax,0(%rdi)','mov %rdx,8(%rdi)','mov %r8,16(%rdi)','mov %r9,24(%rdi)','ret','.size probe_epoch_instruction_test,.-probe_epoch_instruction_test');
  return {patches,assembly,linker:'  .probe_compiler_tls_bridges 0x141e00000 : { KEEP(*(.probe_compiler_tls_bridges)) }',receipt:{mode:'one-site ELF TLS gate',callPatches:patches.length-1,epochBlocks:1,unpatchedGS:'Other cached GS instructions remain untouched and must fail if reached.',exceptionUnwind:'Original Windows C++ exception/unwind delivery remains unsupported; no equivalence claim.'}};
}
module.exports={planTls};
