'use strict';
// Version-pinned BUILD-TIME materialization for a private, fail-fast ROOT probe.
// Not a generic PE loader/converter and not a runnable grandMA2 port.
// Generated vendor-derived sections and ELF must remain private.
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const {inspect} = require('./inspect-pe.cjs');
const {decodeStartup} = require('./decode-onpc-startup.cjs');
const {planTls} = require('./compiler-tls-retarget.cjs');
const expectedHash = '06cd8332f58494bde0e56e2b097993a4ca3cdf02edc0e7acb9607d5cce648924';
const supported = new Map(Object.entries({
  malloc:'probe_malloc', calloc:'probe_calloc', realloc:'probe_realloc', free:'probe_free',
  memcpy:'probe_memcpy', memmove:'probe_memmove', memset:'probe_memset', memcmp:'probe_memcmp',
  strlen:'probe_strlen', strcmp:'probe_strcmp', strncmp:'probe_strncmp', strncpy:'probe_strncpy',
  _strdup:'probe_strdup', strchr:'probe_strchr', _crt_atexit:'probe_crt_atexit',
  _register_onexit_function:'probe_register_onexit',
  _aligned_malloc:'probe_aligned_malloc', _aligned_free:'probe_aligned_free', _aligned_realloc:'probe_aligned_realloc',
  __stdio_common_vsprintf:'probe_stdio_vsprintf', 'ordinal:11':'probe_ipv4_addr',
  sin:'probe_sin', cos:'probe_cos', sinf:'probe_sinf', cosf:'probe_cosf',
  tan:'probe_tan', tanf:'probe_tanf', asin:'probe_asin', asinf:'probe_asinf', acos:'probe_acos',
  acosf:'probe_acosf', atan:'probe_atan', atanf:'probe_atanf', atan2:'probe_atan2', atan2f:'probe_atan2f',
  sinh:'probe_sinh', cosh:'probe_cosh', tanh:'probe_tanh', exp:'probe_exp', log:'probe_log',
  log10:'probe_log10', logf:'probe_logf', pow:'probe_pow', powf:'probe_powf', sqrt:'probe_sqrt',
  sqrtf:'probe_sqrtf', fmod:'probe_fmod', fmodf:'probe_fmodf', floor:'probe_floor', floorf:'probe_floorf',
  ceil:'probe_ceil', ceilf:'probe_ceilf', ldexp:'probe_ldexp', frexp:'probe_frexp', modf:'probe_modf',
  __setusermatherr:'probe_setusermatherr',
  rand:'probe_rand', srand:'probe_srand', labs:'probe_labs', ldiv:'probe_ldiv', div:'probe_div', qsort:'probe_qsort',
  InitializeCriticalSection:'probe_initialize_critical', EnterCriticalSection:'probe_enter_critical',
  LeaveCriticalSection:'probe_leave_critical', DeleteCriticalSection:'probe_delete_critical',
  TryEnterCriticalSection:'probe_try_critical',
  TlsAlloc:'probe_tls_alloc', TlsGetValue:'probe_tls_get', TlsSetValue:'probe_tls_set', TlsFree:'probe_tls_free',
  timeGetDevCaps:'probe_time_get_dev_caps', timeBeginPeriod:'probe_time_begin_period',
  timeEndPeriod:'probe_time_end_period', timeGetTime:'probe_time_get_time',
  GetTickCount:'probe_get_tick_count', GetTickCount64:'probe_get_tick_count64',
}));
const kernelBindings=new Set(['InitializeCriticalSection','EnterCriticalSection','LeaveCriticalSection','DeleteCriticalSection','TryEnterCriticalSection',
  'TlsAlloc','TlsGetValue','TlsSetValue','TlsFree','GetTickCount','GetTickCount64']);
const winmmBindings=new Set(['timeGetDevCaps','timeBeginPeriod','timeEndPeriod','timeGetTime']);
const wslPath = p => {
  const full = path.resolve(p).replace(/\\/g, '/');
  const m = /^([A-Za-z]):\/(.*)$/.exec(full);
  if (!m || /[\r\n"\\]/.test(m[2])) throw new Error('Expected a safe local Windows path');
  return '/mnt/' + m[1].toLowerCase() + '/' + m[2];
};
function generate(file, outputDir, compilerTls=false) {
  const b = fs.readFileSync(file);
  if (crypto.createHash('sha256').update(b).digest('hex') !== expectedHash) throw new Error('Wrong original version');
  const pe = inspect(file), {plain, receipt} = decodeStartup(file);
  const opt = b.readUInt32LE(60) + 24, base = b.readBigUInt64LE(opt + 24);
  const off = rva => {
    const s = pe.sections.find(s => rva >= s.rva && rva-s.rva < s.rawSize);
    if (!s) throw new Error('Unbacked RVA ' + rva.toString(16));
    return s.offset+rva-s.rva;
  };
  const ascii = rva => { const a=off(rva); return b.toString('ascii', a, b.indexOf(0,a)); };
  const dir = b.readUInt32LE(opt + 120), imports = [];
  for (let a=off(dir); b.readUInt32LE(a+12); a+=20) {
    const dll=ascii(b.readUInt32LE(a+12)), original=b.readUInt32LE(a)||b.readUInt32LE(a+16), first=b.readUInt32LE(a+16);
    for (let i=0; i<65536; ++i) {
      const v=b.readBigUInt64LE(off(original)+i*8);
      if (!v) break;
      const symbol=v>>63n?'ordinal:'+(v&65535n):ascii(Number(v)+2);
      const crt = /^(?:VCRUNTIME140|api-ms-win-crt-.*)\.dll$/i.test(dll);
      const kernel=/^KERNEL32\.dll$/i.test(dll)&&kernelBindings.has(symbol);
      const winmm=/^WINMM\.dll$/i.test(dll)&&winmmBindings.has(symbol);
      const ipv4Value=/^WS2_32\.dll$/i.test(dll)&&symbol==='ordinal:11';
      imports.push({id:imports.length,dll,symbol,rva:first+i*8,
        binding:(crt||kernel||winmm||ipv4Value)&&supported.has(symbol)?supported.get(symbol):null});
      if (i===65535) throw new Error('Unterminated imports');
    }
  }
  const tls=compilerTls?planTls(b,pe,fs.readFileSync(path.join(__dirname,'../evidence/native-compiler-tls-gate.txt'),'utf8')):null;
  const patches=imports.map(x=>({rva:x.rva,length:8,assembly:[`.quad ${x.binding||'probe_unresolved_'+x.id}`]})).concat(tls?tls.patches:[]);
  const absolute=path.resolve(outputDir);
  if (fs.existsSync(absolute)) throw new Error('Refusing to overwrite an existing generated directory');
  fs.mkdirSync(absolute,{recursive:true});
  const frozen=path.join(absolute,'original-bytes.bin');
  fs.writeFileSync(frozen,b,{flag:'wx',mode:0o600});
  const prepared=path.join(absolute,'prepared-ctext.bin');
  fs.writeFileSync(prepared,plain,{flag:'wx',mode:0o600});
  const asm=['// Private vendor-derived section materialization, not a PE process image.'];
  const ld=['SECTIONS {'];
  for (let i=0;i<pe.sections.length;++i) {
    const s=pe.sections[i], name='.probe_original_'+i;
    const flags=(s.characteristics&0x20000000)?'ax':(s.characteristics&0x80000000)?'aw':'a';
    asm.push(`.section ${name},"${flags}",@progbits`);
    const points=patches.filter(x=>x.rva>=s.rva&&x.rva+x.length<=s.rva+s.rawSize).sort((a,b)=>a.rva-b.rva);
    const source=s.name==='.ctext'?prepared:frozen;
    const origin=s.name==='.ctext'?0:s.offset;
    let cursor=0;
    for (const item of points) {
      const pos=item.rva-s.rva;
      if (pos<cursor) throw new Error('Overlapping IAT patches');
      if (pos>cursor) asm.push(`.incbin "${wslPath(source)}",${origin+cursor},${pos-cursor}`);
      asm.push(...item.assembly);
      cursor=pos+item.length;
    }
    if (cursor<s.rawSize) asm.push(`.incbin "${wslPath(source)}",${origin+cursor},${s.rawSize-cursor}`);
    ld.push(`  ${name} 0x${(base+BigInt(s.rva)).toString(16)} : { KEEP(*(${name})) }`);
    if (s.virtualSize>s.rawSize) {
      const zero=name+'_zero';
      asm.push(`.section ${zero},"${flags}",@nobits`, `.zero ${s.virtualSize-s.rawSize}`);
      ld.push(`  ${zero} 0x${(base+BigInt(s.rva+s.rawSize)).toString(16)} (NOLOAD) : { KEEP(*(${zero})) }`);
    }
  }
  if(tls){ld.push(tls.linker);asm.push(...tls.assembly);}
  ld.push('} INSERT AFTER .bss;');
  asm.push('.section .text.probe_unresolved,"ax",@progbits');
  for (const item of imports.filter(x=>!x.binding)) {
    asm.push(`.type probe_unresolved_${item.id},@function`, `probe_unresolved_${item.id}:`,
      `mov $${item.id}, %edi`, 'mov (%rsp), %rsi', 'jmp probe_unresolved',
      `.size probe_unresolved_${item.id}, .-probe_unresolved_${item.id}`);
  }
  asm.push('.section .note.GNU-stack,"",@progbits');
  const initializers=[];
  for (let r=0xc154d0;r<0xc1af40;r+=8) { const v=b.readBigUInt64LE(off(r)); if(v)initializers.push(v); }
  const header=['/* Generated private probe metadata; input SHA256 '+expectedHash+' */',
    '#define PROBE_COMPILER_TLS_GATE '+(compilerTls?1:0),
    'static const char *const original_import_names[] = {',
    ...imports.map(x=>'  '+JSON.stringify(x.dll+'!'+x.symbol)+','), '};',
    'static const uintptr_t original_initializers[] = {',
    ...initializers.map(x=>'  UINT64_C(0x'+x.toString(16)+'),'), '};'];
  fs.writeFileSync(path.join(absolute,'image.S'),asm.join('\n')+'\n');
  fs.writeFileSync(path.join(absolute,'image.ld'),ld.join('\n')+'\n');
  fs.writeFileSync(path.join(absolute,'metadata.h'),header.join('\n')+'\n');
  const manifest={sourceSHA256:expectedHash,preparedSHA256:receipt.preparedSHA256,
    originalEntryNotUsed:true,peHeadersNotMaterialized:true,windowsDLLsNotMaterialized:true,
    runtimePELoader:false,tebEmulation:false,sectionCount:pe.sections.length,
    importedNames:imports.length,nativeBindings:imports.filter(x=>x.binding),
    initializers:initializers.length,rootConstructor:'0x140129450',
    compilerTls:tls?{...tls.receipt,patches:tls.patches.map(({rva,length,expected})=>({rva,length,expected}))}:null,
    limitations:['Private fail-fast experiment, not a complete application or proven engine API.',
      'Original C++ initializers and ROOT may require unsupported runtime contracts; errors must stop the probe.',
      'No device/network/file-output bindings; external effects additionally require Linux syscall confinement.']};
  fs.writeFileSync(path.join(absolute,'manifest.json'),JSON.stringify(manifest,null,2)+'\n');
  return {outputDirectory:absolute,...manifest};
}
if(require.main===module) {
  if(process.argv.length!==4&&(process.argv.length!==5||process.argv[4]!=='--compiler-tls')) throw new Error('Usage: node generate-native-core-probe.cjs <original-exe> <new-private-directory> [--compiler-tls]');
  process.stdout.write(JSON.stringify(generate(process.argv[2],process.argv[3],process.argv[4]==='--compiler-tls'),null,2)+'\n');
}
module.exports={generate};
