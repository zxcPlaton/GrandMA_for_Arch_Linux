// Static analysis report; never executes the target program.
// @category Research
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
public class FirstPass extends GhidraScript {
 public void run() throws Exception {
  String[] args = getScriptArgs();
  if(args.length!=1) throw new IllegalArgumentException("Expected report path");
  try(PrintWriter out=new PrintWriter(new FileWriter(args[0]))) {
   out.println("Program: "+currentProgram.getName());
   out.println("Language: "+currentProgram.getLanguageID());
   out.println("Image base: "+currentProgram.getImageBase());
   out.println("Functions recovered: "+currentProgram.getFunctionManager().getFunctionCount());
   out.println("Analysis is bounded; recovered functions and pseudocode may be incomplete.");
   SymbolIterator syms=currentProgram.getSymbolTable().getExternalSymbols();
   while(syms.hasNext()&&!monitor.isCancelled()) {
    Symbol s=syms.next(); String n=s.getName();
    if(n.contains("Direct3DCreate9")||n.contains("WinUsb_Initialize")||n.contains("D3DXCreateEffect")||n.contains("LoadLibrary")) {
     out.println("IMPORT "+s.getParentNamespace()+"::"+n+" "+s.getAddress());
     for(Reference r:currentProgram.getReferenceManager().getReferencesTo(s.getAddress())) out.println("  reference "+r.getFromAddress());
    }
   }
   DecompInterface dc=new DecompInterface();
   try {
    dc.openProgram(currentProgram);
    SymbolIterator entries=currentProgram.getSymbolTable().getSymbols("entry");
    if(entries.hasNext()) {
     Symbol entry=entries.next(); Function f=currentProgram.getFunctionManager().getFunctionAt(entry.getAddress());
     if(f!=null) {
      out.println("ENTRY "+f.getEntryPoint());
      DecompileResults result=dc.decompileFunction(f,30,monitor);
      if(result.decompileCompleted()) out.println(result.getDecompiledFunction().getC());
      else out.println("Decompilation incomplete: "+result.getErrorMessage());
     }
    }
   } finally { dc.dispose(); }
  }
 }
}
