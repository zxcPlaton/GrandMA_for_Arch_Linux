// @category Research
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;
public class InspectAddresses extends GhidraScript {
 public void run() throws Exception {
  String[] args=getScriptArgs();Set<Address> functions=new LinkedHashSet<>();DecompInterface dc=new DecompInterface();
  try(PrintWriter out=new PrintWriter(new FileWriter(args[0]))) {
   out.println("Program: "+currentProgram.getName());dc.openProgram(currentProgram);
   for(int i=1;i<args.length;i++) {
    Address a=toAddr(args[i]);out.println("ADDRESS "+a);
    try {
     byte[] data=new byte[128];int n=currentProgram.getMemory().getBytes(a,data);
     for(int j=0;j<n;j++)out.printf("%02x",data[j]&255);out.println();
    } catch(ghidra.program.model.mem.MemoryAccessException e) { out.println("Bytes unavailable: "+e.getMessage()); }
    ReferenceIterator refs=currentProgram.getReferenceManager().getReferencesTo(a);
    while(refs.hasNext()) {
     Reference r=refs.next();Function f=currentProgram.getFunctionManager().getFunctionContaining(r.getFromAddress());
     out.println("Reference "+r.getFromAddress()+" function "+(f==null?"unknown":f.getEntryPoint()));
     if(f!=null)functions.add(f.getEntryPoint());
    }
   }
   int count=0;
   for(Address a:functions) {
    if(count++>=12)break;
    Function f=currentProgram.getFunctionManager().getFunctionAt(a);out.println("FUNCTION "+a);
    DecompileResults r=dc.decompileFunction(f,20,monitor);
    if(r.decompileCompleted())out.println(r.getDecompiledFunction().getC());else out.println(r.getErrorMessage());
   }
  }finally{dc.dispose();}
 }
}
