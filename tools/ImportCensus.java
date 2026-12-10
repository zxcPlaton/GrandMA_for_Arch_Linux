// @category Research
// Count, per imported DLL and per imported symbol, how many distinct functions
// reference the import thunk. This is a bounded architectural census, not a
// full analysis pass: it uses the import table and the reference database.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;
public class ImportCensus extends GhidraScript {
  public void run() throws Exception {
    String[] args=getScriptArgs();
    PrintWriter out=new PrintWriter(new FileWriter(args[0]));
    try {
      out.println("Program: "+currentProgram.getName());
      Map<String,Integer> funcsByDll=new TreeMap<>();
      Map<String,Integer> sitesByDll=new TreeMap<>();
      Map<String,Integer> funcsBySymbol=new TreeMap<>();
      Map<String,Integer> unresolvedFuncs=new TreeMap<>();
      Map<String,Set<String>> symbolDll=new TreeMap<>();
      SymbolIterator it=currentProgram.getSymbolTable().getAllSymbols(true);
      int externalSymbols=0, withRefs=0;
      while(it.hasNext()){
        Symbol s=it.next();
        if(!s.isExternal())continue;
        externalSymbols++;
        Symbol parent=s.getParentSymbol();
        String dll=parent==null?"?":parent.getName();
        ReferenceIterator refs=currentProgram.getReferenceManager().getReferencesTo(s.getAddress());
        Set<Address> callers=new HashSet<>();
        int sites=0;
        while(refs.hasNext()){
          Reference r=refs.next();
          sites++;
          Function f=currentProgram.getFunctionManager().getFunctionContaining(r.getFromAddress());
          callers.add(f==null?r.getFromAddress():f.getEntryPoint());
        }
        if(sites==0){unresolvedFuncs.merge(dll,1,Integer::sum);continue;}
        withRefs++;
        symbolDll.put(dll+"!"+s.getName(),Set.of(dll));
        funcsByDll.merge(dll,callers.size(),Integer::sum);
        sitesByDll.merge(dll,sites,Integer::sum);
        funcsBySymbol.put(dll+"!"+s.getName(),callers.size());
      }
      out.println("EXTERNAL_SYMBOLS "+externalSymbols+" WITH_REFERENCES "+withRefs);
      out.println("BY_DLL dll functions sites");
      for(String d:funcsByDll.keySet())
        out.println("  "+d+" "+funcsByDll.get(d)+" "+sitesByDll.get(d)+"");
      out.println("NO_REFERENCES_BY_DLL");
      for(String d:unresolvedFuncs.keySet())out.println("  "+d+" "+unresolvedFuncs.get(d));
      out.println("TOP_SYMBOLS symbol functions");
      funcsBySymbol.entrySet().stream().sorted((a,b)->b.getValue()-a.getValue()).limit(60)
        .forEach(e->out.println("  "+e.getKey()+" "+e.getValue()));
      out.println("REPORT COMPLETE");
    } finally { out.close(); }
  }
}
