// @category Research
// Transitive reachability: how many internal functions can reach a Windows
// subsystem import through the call graph (reverse BFS from direct users).
// This quantifies the adaptation surface, it does not plan the port.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;
public class ImportReach extends GhidraScript {
  public void run() throws Exception {
    String[] args=getScriptArgs();
    PrintWriter out=new PrintWriter(new FileWriter(args[0]));
    try {
      FunctionManager fm=currentProgram.getFunctionManager();
      Set<Address> seed=new HashSet<>();
      Map<String,Set<Address>> seedsByClass=new TreeMap<>();
      SymbolIterator it=currentProgram.getSymbolTable().getAllSymbols(true);
      while(it.hasNext()){
        Symbol s=it.next();
        if(!s.isExternal())continue;
        Symbol parent=s.getParentSymbol();
        String dll=parent==null?"?":parent.getName().toUpperCase(Locale.ROOT);
        if(dll.startsWith("API-MS-WIN-CRT")||dll.startsWith("VCRUNTIME")||dll.startsWith("MSVCP"))continue;
        String cls=classify(dll);
        ReferenceIterator refs=currentProgram.getReferenceManager().getReferencesTo(s.getAddress());
        while(refs.hasNext()){
          Reference r=refs.next();
          Function f=fm.getFunctionContaining(r.getFromAddress());
          if(f==null||f.isExternal())continue;
          seed.add(f.getEntryPoint());
          seedsByClass.computeIfAbsent(cls,k->new HashSet<>()).add(f.getEntryPoint());
        }
      }
      // Reverse call graph.
      Map<Address,Set<Address>> callers=new HashMap<>();
      for(Function f:fm.getFunctions(true)){
        if(f.isExternal()||f.isThunk())continue;
        Address to=f.getEntryPoint();
        for(Address from: f.getBody().getAddresses(true)){
          for(Reference r:currentProgram.getReferenceManager().getReferencesFrom(from)){
            if(r.getReferenceType()!=RefType.UNCONDITIONAL_CALL&&r.getReferenceType()!=RefType.CONDITIONAL_CALL)continue;
            Function g=fm.getFunctionContaining(r.getToAddress());
            if(g==null||g.isExternal())continue;
            callers.computeIfAbsent(g.getEntryPoint(),k->new HashSet<>()).add(to);
          }
        }
      }
      Set<Address> reached=new HashSet<>(seed);
      ArrayDeque<Address> queue=new ArrayDeque<>(seed);
      while(!queue.isEmpty()){
        Address a=queue.poll();
        for(Address c:callers.getOrDefault(a,Set.of()))
          if(reached.add(c))queue.add(c);
      }
      int total=0,indirect=0;
      for(Function f:fm.getFunctions(true)){
        if(f.isExternal()||f.isThunk())continue;
        total++;
        if(f.getEntryPoint().getOffset()==0)indirect++;
      }
      out.println("TOTAL_INTERNAL_FUNCTIONS "+total);
      out.println("DIRECT_WINDOWS_USERS "+seed.size());
      out.println("DIRECT_BY_CLASS");
      for(String c:seedsByClass.keySet())out.println("  "+c+" "+seedsByClass.get(c).size());
      out.println("TRANSITIVE_WINDOWS_USERS "+reached.size());
      out.println("CALLGRAPH_EDGES "+callers.values().stream().mapToInt(Set::size).sum());
      out.println("SHARE "+(total==0?0:(100.0*reached.size()/total)));
      out.println("REPORT COMPLETE");
    } finally { out.close(); }
  }
  private static String classify(String dll){
    if(dll.startsWith("USER32")||dll.startsWith("GDI32")||dll.startsWith("GDIPLUS")||dll.startsWith("UXTHEME")||dll.startsWith("SHELL32")||dll.startsWith("SHLWAPI")||dll.startsWith("WINSPOOL"))return "UI";
    if(dll.startsWith("D3D")||dll.startsWith("DINPUT")||dll.startsWith("DSOUND"))return "GRAPHICS";
    if(dll.startsWith("WS2_32")||dll.startsWith("WININET")||dll.startsWith("IPHLPAPI")||dll.startsWith("WTSAPI"))return "NETWORK";
    if(dll.startsWith("WINUSB")||dll.startsWith("SETUPAPI"))return "DEVICE";
    if(dll.startsWith("WINMM"))return "AUDIO";
    return "WIN32";
  }
}
