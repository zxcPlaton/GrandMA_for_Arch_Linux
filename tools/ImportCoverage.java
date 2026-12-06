// @category Research
// Coverage arithmetic: what share of the program's functions depend on which
// Windows subsystem, and what the union looks like. Bounded census only.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;
public class ImportCoverage extends GhidraScript {
  public void run() throws Exception {
    String[] args=getScriptArgs();
    PrintWriter out=new PrintWriter(new FileWriter(args[0]));
    try {
      out.println("Program: "+currentProgram.getName());
      Map<Address,Set<String>> deps=new HashMap<>();
      Map<String,Set<Address>> bySub=new TreeMap<>();
      SymbolIterator it=currentProgram.getSymbolTable().getAllSymbols(true);
      while(it.hasNext()){
        Symbol s=it.next();
        if(!s.isExternal())continue;
        Symbol parent=s.getParentSymbol();
        String dll=parent==null?"?":parent.getName().toUpperCase(Locale.ROOT);
        String sub=classify(dll);
        ReferenceIterator refs=currentProgram.getReferenceManager().getReferencesTo(s.getAddress());
        while(refs.hasNext()){
          Reference r=refs.next();
          Address a=r.getFromAddress();
          deps.computeIfAbsent(a,k->new HashSet<>()).add(sub);
          bySub.computeIfAbsent(sub,k->new HashSet<>()).add(a);
        }
      }
      int total=0;
      for(Function f:currentProgram.getFunctionManager().getFunctions(true)){
        if(f.isExternal()||f.isThunk())continue;
        total++;
      }
      out.println("TOTAL_INTERNAL_FUNCTIONS "+total);
      for(String sub:bySub.keySet())
        out.println("  "+sub+" "+bySub.get(sub).size());
      // Union: functions depending on any Windows subsystem vs only CRT.
      int winOnly=0, crtOnly=0, both=0, none=0;
      Map<Address,Set<String>> perFunc=new HashMap<>();
      for(Map.Entry<Address,Set<String>> e:deps.entrySet()){
        Function f=currentProgram.getFunctionManager().getFunctionContaining(e.getKey());
        Address key=f==null?e.getKey():f.getEntryPoint();
        perFunc.computeIfAbsent(key,k->new HashSet<>()).addAll(e.getValue());
      }
      for(Set<String> subs:perFunc.values()){
        boolean w=subs.contains("WIN32"), u=subs.contains("UI"), g=subs.contains("GRAPHICS"),
                n=subs.contains("NETWORK"), d=subs.contains("DEVICE"), a=subs.contains("AUDIO");
        boolean c=subs.contains("CRT");
        if(w||u||g||n||d||a)winOnly++;
        else if(c)crtOnly++;
        else none++;
      }
      out.println("FUNCTIONS_WITH_ANY_WINDOWS_SUBSYSTEM "+winOnly);
      out.println("FUNCTIONS_ONLY_CRT "+crtOnly);
      out.println("FUNCTIONS_NO_IMPORTS "+none);
      out.println("FUNCTIONS_WITH_ANY_IMPORT "+perFunc.size());
      out.println("REPORT COMPLETE");
    } finally { out.close(); }
  }
  private static String classify(String dll){
    if(dll.startsWith("API-MS-WIN-CRT")||dll.startsWith("VCRUNTIME")||dll.startsWith("MSVCP"))return "CRT";
    if(dll.startsWith("USER32")||dll.startsWith("GDI32")||dll.startsWith("GDIPLUS")||dll.startsWith("UXTHEME")||dll.startsWith("SHELL32")||dll.startsWith("SHLWAPI")||dll.startsWith("WINSPOOL")||dll.startsWith("COMDLG"))return "UI";
    if(dll.startsWith("D3D")||dll.startsWith("DINPUT")||dll.startsWith("DSOUND"))return "GRAPHICS";
    if(dll.startsWith("WS2_32")||dll.startsWith("WININET")||dll.startsWith("IPHLPAPI")||dll.startsWith("WTSAPI"))return "NETWORK";
    if(dll.startsWith("WINUSB")||dll.startsWith("SETUPAPI")||dll.startsWith("ADVAPI32"))return dll.startsWith("ADVAPI32")?"WIN32":"DEVICE";
    if(dll.startsWith("WINMM"))return "AUDIO";
    return "WIN32";
  }
}
