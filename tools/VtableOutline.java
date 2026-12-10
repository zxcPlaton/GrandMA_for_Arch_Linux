// Static read-only vtable navigation; no disassembly, function creation or target execution.
// @category Research
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.mem.MemoryBlock;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.util.Set;
public class VtableOutline extends GhidraScript {
 public void run() throws Exception {
  String[] args=getScriptArgs();
  if(args.length<2)throw new IllegalArgumentException("Output and table addresses required");
  try(PrintWriter out=new PrintWriter(new FileWriter(args[0]))){
   out.println("Program: "+currentProgram.getName()+"; static cached-analysis outline only");
   for(int i=1;i<args.length;i++){
    Address table=toAddr(args[i]);out.println("VTABLE "+table);
    for(int slot=0;slot<256;slot++){
     monitor.checkCancelled();
     Address target=toAddr(currentProgram.getMemory().getLong(table.add(slot*8L)));
     MemoryBlock block=currentProgram.getMemory().getBlock(target);
     if(block==null||!block.isExecute()){
      out.printf("STOP +%x target=%s not in executable memory%n",slot*8,target);break;
     }
     Function f=currentProgram.getFunctionManager().getFunctionAt(target);
     out.printf("SLOT +%x -> %s",slot*8,target);
     if(f==null){out.println(" no recovered entry");continue;}
     Set<Function> callees=f.getCalledFunctions(monitor);
     out.printf(" bytes=%d calls=%d",f.getBody().getNumAddresses(),callees.size());
     int shown=0;for(Function callee:callees){if(shown++==12)break;out.print(" "+callee.getEntryPoint());}
     out.println();
    }
   }
   out.println("Bounded to 256 slots per table. Missing cached entries/indirect calls remain unknown.");
  }
 }
}
