// @category Research
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;
import java.io.*;
public class CompilerTlsGateReport extends GhidraScript {
 private String hex(byte[] b){StringBuilder s=new StringBuilder();for(byte v:b)s.append(String.format("%02x",v&255));return s.toString();}
 public void run() throws Exception {
  String[] args=getScriptArgs();if(args.length!=1)throw new IllegalArgumentException("Output path required");
  try(PrintWriter out=new PrintWriter(new FileWriter(args[0]))){
   out.println("Cached static disassembly only; not a complete reachable-code proof.");
   Address site=toAddr("1402cf43a");byte[] original=new byte[20];currentProgram.getMemory().getBytes(site,original);
   out.println("TLS_BLOCK "+site+" "+hex(original));
   for(int i=1;i<20;i++){
    ReferenceIterator refs=currentProgram.getReferenceManager().getReferencesTo(site.add(i));
    while(refs.hasNext())out.println("INTERIOR_REFERENCE "+site.add(i)+" "+refs.next());
   }
   for(String target:new String[]{"140b58eec","140b58e8c","140b58e5c"}){
    Address a=toAddr(target);ReferenceIterator refs=currentProgram.getReferenceManager().getReferencesTo(a);int calls=0;
    while(refs.hasNext()){
     Reference r=refs.next();Instruction ins=currentProgram.getListing().getInstructionAt(r.getFromAddress());
     if(ins!=null&&ins.getLength()==5&&(ins.getMnemonicString().equals("CALL")||ins.getMnemonicString().equals("JMP"))){
      out.println("DIRECT "+target+" "+ins.getAddress()+" "+hex(ins.getBytes()));calls++;
     }else out.println("OTHER_REFERENCE "+target+" "+r.getFromAddress()+" "+r.getReferenceType());
    }
    out.println("DIRECT_COUNT "+target+" "+calls);
   }
   MemoryBlock text=currentProgram.getMemory().getBlock(".text");if(text==null)throw new IllegalStateException("No .text block");
   InstructionIterator instructions=currentProgram.getListing().getInstructions(text.getStart(),true);long count=0;int gs=0;
   while(instructions.hasNext()){
    monitor.checkCancelled();Instruction ins=instructions.next();if(!text.contains(ins.getAddress()))break;count++;
    if(ins.toString().contains("GS:")){out.println("CACHED_GS "+ins.getAddress()+" "+hex(ins.getBytes())+" "+ins);gs++;}
   }
   out.println("CACHED_INSTRUCTIONS "+count);out.println("CACHED_GS_COUNT "+gs);out.println("REPORT COMPLETE");
  }
 }
}
