// @category Research
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import java.io.*;
public class VirtualMethods extends GhidraScript {
 public void run() throws Exception {
  String[] args=getScriptArgs();DecompInterface dc=new DecompInterface();dc.openProgram(currentProgram);
  try(PrintWriter out=new PrintWriter(new FileWriter(args[0]))){
   out.println("Program: "+currentProgram.getName());
   for(int i=1;i<args.length;i++){
    String[] specification=args[i].split(":",2);
    Address table=toAddr(specification[0]);out.println("VTABLE "+table);
    int[] offsets=new int[]{0xb0,0x278,0x2a8,0x320,0x328};
    if(specification.length==2){
     String[] fields=specification[1].split(",");if(fields.length>16)throw new IllegalArgumentException("Too many slots");
     offsets=new int[fields.length];for(int j=0;j<fields.length;j++){offsets[j]=Integer.parseInt(fields[j],16);if(offsets[j]<0||offsets[j]>4096)throw new IllegalArgumentException("Slot out of range");}
    }
    for(int offset:offsets){
     long pointer=currentProgram.getMemory().getLong(table.add(offset));
     Address address=toAddr(pointer);out.printf("SLOT +%x -> %s%n",offset,address);
     Function f=currentProgram.getFunctionManager().getFunctionAt(address);
     if(f==null){out.println("No function entry; not decompiled");continue;}
     DecompileResults r=dc.decompileFunction(f,20,monitor);
     out.println(r.decompileCompleted()?r.getDecompiledFunction().getC():r.getErrorMessage());
    }
   }
  }finally{dc.dispose();}
 }
}
