// @category Research
// Bounded audit of dynamic-TLS and timer-service consumers.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;
public class DynamicTlsReport extends GhidraScript {
  static final String[] WANTED={"TlsAlloc","TlsGetValue","TlsSetValue","TlsFree",
    "timeGetDevCaps","timeBeginPeriod","timeEndPeriod","timeGetTime","GetTickCount","GetTickCount64"};
  public void run() throws Exception {
    String[] args=getScriptArgs();
    PrintWriter out=new PrintWriter(new FileWriter(args[0]));
    int limit=args.length>1?Integer.parseInt(args[1]):40;
    DecompInterface dc=new DecompInterface();
    try {
      out.println("Program: "+currentProgram.getName());
      dc.openProgram(currentProgram);
      Map<String,Set<Address>> callers=new LinkedHashMap<>();
      Map<String,List<String>> sites=new LinkedHashMap<>();
      for(String w:WANTED){callers.put(w,new LinkedHashSet<>());sites.put(w,new ArrayList<>());}
      ReferenceIterator refs=currentProgram.getReferenceManager().getReferencesTo(
        currentProgram.getAddressFactory().getDefaultAddressSpace().getAddress(0));
      // Enumerate symbols instead: external symbols have no referencesTo target easily.
      for(Symbol s:currentProgram.getSymbolTable().getExternalSymbols()){
        String name=s.getName();
        if(!callers.containsKey(name))continue;
        ReferenceIterator it=currentProgram.getReferenceManager().getReferencesTo(s.getAddress());
        while(it.hasNext()){
          Reference r=it.next();
          Function f=currentProgram.getFunctionManager().getFunctionContaining(r.getFromAddress());
          String who=f==null?"unknown":f.getEntryPoint().toString();
          callers.get(name).add(f==null?r.getFromAddress():f.getEntryPoint());
          sites.get(name).add(who+"@"+r.getFromAddress());
        }
      }
      for(String w:WANTED){
        out.println("SYMBOL "+w+" callers="+callers.get(w).size());
        for(String s:sites.get(w))out.println("  SITE "+s);
      }
      Set<Address> all=new LinkedHashSet<>();
      for(Set<Address> v:callers.values())all.addAll(v);
      out.println("DISTINCT_FUNCTIONS "+all.size());
      int n=0;
      for(Address a:all){
        if(n++>=limit){out.println("DECOMPILE_LIMIT_REACHED "+a);break;}
        Function f=currentProgram.getFunctionManager().getFunctionAt(a);
        out.println("FUNCTION "+a+(f==null?" MISSING":""));
        if(f==null)continue;
        DecompileResults r=dc.decompileFunction(f,30,monitor);
        if(r.decompileCompleted())out.println(r.getDecompiledFunction().getC());
        else out.println("DECOMPILE_ERROR "+r.getErrorMessage());
      }
      out.println("REPORT COMPLETE");
    } finally { dc.dispose(); out.close(); }
  }
}
