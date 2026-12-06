// Parallel read-only audits. Only mission C uses Ghidra (project lock is exclusive).
// Workflow script body: runs.all(...) returns ordered results.
const ROOT = 'C:/Users/mman9/grandma2-linux-research';
const common = `Workspace: ${ROOT}. Read ${ROOT}/AGENTS.md first: bounded, hypothesis-driven work; no general inventories; no generic Windows-compatibility runtime; vendor-derived bytes stay private. Do not modify application code, existing evidence files, or private generated dirs. Create only NEW files under evidence/. Every factual claim must cite an address, symbol, or existing evidence file. No readiness percentages.`;

const jobs = [
  {
    key: 'exceptions', agent: 'researcher',
    task: `${common}

MISSION A - MSVC C++ exception/unwind reality check (no Ghidra needed).
Read evidence/native-compiler-tls-first-runtime.log, evidence/native-language-gate-progress.md, evidence/native-compiler-tls-route.md, evidence/native-crt-startup.txt, evidence/native-application-initialization.txt.
1. State exactly how many of the 2893 initializers ran before the stop (index 1038, TlsAlloc) and what ran before them.
2. List which initializers in that executed range are known to call __CxxThrowException/_CxxThrowException/RaiseException/_invalid_parameter/abort, if evidence exists. Do not speculate: if evidence is absent, say absent.
3. State plainly which exception/unwind/CRT teardown features remain UNSUPPORTED in the probe, and which original code would need them.
Deliver a concise report to evidence/native-audit-exceptions.md and return a <=15 line summary.`
  },
  {
    key: 'tls_timers', agent: 'researcher',
    task: `${common}

MISSION B - dynamic TLS + timer backend contract (no Ghidra needed).
Read evidence/native-dynamic-tls-boundary.txt, evidence/native-tls-helper-cluster.txt, evidence/native-dynamic-tls-consumers.txt, evidence/native-tls-initial-state.json, experiments/native-core/language.c, experiments/native-core/probe.c.
1. Extract the exact semantics the original expects at the observed sites: TlsAlloc 2 sites, TlsGetValue 42 sites, TlsSetValue 2 sites, TlsFree 2 sites. What is stored per thread, who reads it, lifetime, and what destructor 0x140c02760 does.
2. Determine whether the index in global 0x1413997fc is compared against TLS_OUT_OF_INDEXES (0xFFFFFFFF) or 0 anywhere in the decompiled excerpt; quote the code.
3. Describe observable timer contracts (timeGetDevCaps/timeBeginPeriod/timeEndPeriod/timeGetTime/GetTickCount) as used in the available decompiled code: units, period, monotonicity requirement.
4. Propose a minimal native backend: exact C function signatures, invariants, and explicit failure modes. Forbid TEB and fake success.
Deliver evidence/native-audit-tls-timers.md and return a <=20 line summary.`
  },
  {
    key: 'win32', agent: 'researcher',
    task: `${common}

MISSION C - Win32 surface triage for the pre-ROOT path. You are the ONLY child allowed to use Ghidra; the project lock is exclusive.
Ghidra: JAVA_HOME="C:\\Program Files\\JetBrains\\PyCharm 2026.2.1\\jbr", project ${ROOT}/ghidra (grandma2.gpr), analyzeHeadless.bat with -process gma2onpc.exe -noanalysis -readOnly -scriptPath ${ROOT}/tools. Existing scripts: DecompileAt.java, InstructionsAt.java, InspectAddresses.java, DynamicTlsReport.java. Save NEW evidence files only; if the project is locked, wait 60s and retry once, then report.
Facts: 626 imports, only 30 bound; unbound imports abort via probe_unresolved. Stop is at initializer1038 (0x40e) inside 0x140072920 calling TlsAlloc.
1. For initializers up to index 1038, which unbound Win32 imports are actually reachable? Cite initializer index, function address, call site.
2. Group the 385 Win32/UI/D3D imports into: needed before ROOT, needed for window/UI creation, needed only for devices/audio/network. Counts, not guesses.
3. Give the smallest ordered list of native replacements needed to get past 1038, with a reason each is unavoidable.
Deliver evidence/native-audit-win32-triage.md plus raw Ghidra output files, and return a <=20 line summary.`
  },
  {
    key: 'engine', agent: 'researcher',
    task: `${common}

MISSION D - engine boundary: ROOT, show load, effect, Store (no Ghidra; use existing evidence).
Read evidence/native-root-call-abi.txt, evidence/native-root-boundary.txt, evidence/effect-*.txt, evidence/show-*.txt, evidence/native-start-show-roots.json, evidence/native-rpu-show-roots.json, evidence/native-engine-boundary-contracts.txt, src/*.cpp, include/gma2/*.hpp.
1. List the concrete API sequence the original uses to (a) construct ROOT, (b) load a .show.gz, (c) create/execute an effect, (d) Store/save. Cite function addresses and verified callers only; mark anything unverified.
2. Compare with what src/ and include/ already implement, and name the exact missing links.
3. Propose the smallest end-to-end behavioural test runnable without the full UI (ROOT + LoadShow + one command + save to a NEW file) and what evidence would count as a pass.
Deliver evidence/native-audit-engine-boundary.md and return a <=20 line summary.`
  }
];
return (await runs.all(jobs)).map(r => `### ${r.key} ok=${r.ok}\n${String(r.output || '').slice(0, 3000)}`).join('\n\n');
