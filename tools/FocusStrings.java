// Recover code references to exact string leads; static only.
// @category Research
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
public class FocusStrings extends GhidraScript {
 public void run() throws Exception {
  String[] args=getScriptArgs();
  if(args.length<2)throw new IllegalArgumentException("Output path and exact string leads required");
  Set<Address> functions=new LinkedHashSet<>();
  try(PrintWriter out=new PrintWriter(new FileWriter(args[0]))) {
   out.println("Program: "+currentProgram.getName());
   out.println("Function count: "+currentProgram.getFunctionManager().getFunctionCount());
   for(int i=1;i<args.length;i++) {
    out.println("STRING "+args[i]);
    Address at=currentProgram.getMemory().findBytes(currentProgram.getMinAddress(),args[i].getBytes(StandardCharsets.US_ASCII),null,true,monitor);
    if(at==null){out.println("Not found");continue;}
    out.println("Address: "+at);
    ReferenceIterator refs=currentProgram.getReferenceManager().getReferencesTo(at);
    while(refs.hasNext()) {
     Reference r=refs.next();Function f=currentProgram.getFunctionManager().getFunctionContaining(r.getFromAddress());
     out.println("Reference: "+r.getFromAddress()+" function: "+(f==null?"unknown":f.getEntryPoint()));
     if(f!=null)functions.add(f.getEntryPoint());
    }
   }
   DecompInterface dc=new DecompInterface();
   try {
    dc.openProgram(currentProgram);int count=0;
    for(Address a:functions) {
     if(count++>=8)break;
     Function f=currentProgram.getFunctionManager().getFunctionAt(a);out.println("FUNCTION "+a);
     DecompileResults result=dc.decompileFunction(f,20,monitor);
     if(result.decompileCompleted())out.println(result.getDecompiledFunction().getC());
     else out.println("Incomplete: "+result.getErrorMessage());
    }
   }finally{dc.dispose();}
   out.println("Static, bounded decompilation; behavior and inferred types require verification.");
  }
 }
}
