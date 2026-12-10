// @category Research
// Static constant recovery only: never executes target initializers.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.pcode.*;
import java.io.*;
import java.util.*;
public class RegistryReport extends GhidraScript {
 private Long constant(Varnode v,int depth) {
  if(v==null||depth>12)return null;
  if(v.isConstant())return v.getOffset();
  PcodeOp op=v.getDef();if(op==null)return null;
  int code=op.getOpcode();
  if(code==PcodeOp.COPY||code==PcodeOp.CAST||code==PcodeOp.INT_ZEXT)return constant(op.getInput(0),depth+1);
  if(code==PcodeOp.PTRSUB||code==PcodeOp.INT_ADD||code==PcodeOp.INT_SUB||code==PcodeOp.INT_MULT){
   Long a=constant(op.getInput(0),depth+1),b=constant(op.getInput(1),depth+1);
   if(a==null||b==null)return null;
   if(code==PcodeOp.INT_SUB)return a-b;if(code==PcodeOp.INT_MULT)return a*b;return a+b;
  }
  if(code==PcodeOp.PTRADD){
   Long a=constant(op.getInput(0),depth+1),b=constant(op.getInput(1),depth+1),c=constant(op.getInput(2),depth+1);
   return a==null||b==null||c==null?null:a+b*c;
  }
  return null;
 }
 private String hex(Long n){return n==null?"?":String.format("%x",n);}
 private String cstring(Long n){
  if(n==null||n==0)return "?";
  try {StringBuilder s=new StringBuilder();for(int i=0;i<256;i++){
   int b=currentProgram.getMemory().getByte(toAddr(n+i))&255;if(b==0)return s.toString();
   if(b<32||b>126)return "?non-ascii";s.append((char)b);
  }}catch(Exception e){return "?unreadable";}return "?unterminated";
 }
 public void run() throws Exception {
  String[] args=getScriptArgs();int start=args.length>1?Integer.parseInt(args[1]):0;
  long target=0x140173910L;
  Set<Address> entries=new TreeSet<>();
  for(Reference r:currentProgram.getReferenceManager().getReferencesTo(toAddr(target))){
   Function f=currentProgram.getFunctionManager().getFunctionContaining(r.getFromAddress());if(f!=null)entries.add(f.getEntryPoint());
  }
  DecompInterface dc=new DecompInterface();dc.openProgram(currentProgram);
  long deadline=System.nanoTime()+90_000_000_000L;
  try(PrintWriter out=new PrintWriter(new FileWriter(args[0]));PrintWriter bodies=new PrintWriter(new FileWriter(args[0]+".decompiled.txt"))){
   out.println("# Static initializer constants. Unknown fields are '?'; no target code executed.");
   out.println("initializer\tdescriptor\tclass_id\tname\tfactory\tparent\tidentity_category");int index=0;
   for(Address entry:entries){
    if(index++<start)continue;
    if(System.nanoTime()>deadline){out.println("# resume_index="+(index-1));break;}
    Function f=currentProgram.getFunctionManager().getFunctionAt(entry);
    DecompileResults result=dc.decompileFunction(f,5,monitor);
    bodies.println("FUNCTION "+entry);
    if(!result.decompileCompleted()||result.getHighFunction()==null){out.println("# incomplete "+entry+" "+result.getErrorMessage());continue;}
    bodies.println(result.getDecompiledFunction().getC());
    Map<Long,Long> stores=new HashMap<>();List<Long> registrations=new ArrayList<>();
    Iterator<PcodeOpAST> ops=result.getHighFunction().getPcodeOps();
    while(ops.hasNext()){
     PcodeOpAST op=ops.next();int code=op.getOpcode();
     if(entry.getOffset()==0x140010f10L)bodies.println("PCODE "+op);
     if(code==PcodeOp.CALL&&op.getInput(0).getOffset()==target&&op.getNumInputs()>1){Long base=constant(op.getInput(1),0);if(base!=null)registrations.add(base);}
     if(code==PcodeOp.STORE){Long address=constant(op.getInput(1),0),value=constant(op.getInput(2),0);if(address!=null&&value!=null)stores.put(address,value);}
     Varnode output=op.getOutput();
     if(output!=null&&output.isAddress()){
      Long value=constant(output,0);if(value!=null)stores.put(output.getOffset(),value);
     }
    }
    if(registrations.isEmpty())out.println("# unresolved_registration "+entry);
    for(long base:registrations){
     Long id=stores.get(base+8),name=stores.get(base+0x10);
     out.println(entry+"\t"+hex(base)+"\t"+(id==null?"?":Long.toUnsignedString(id))+"\t"+cstring(name)+"\t"+hex(stores.get(base+0x18))+"\t"+hex(stores.get(base+0x20))+"\t"+hex(stores.get(base+0x30)));
    }
    out.flush();bodies.flush();
   }
   out.println("# callers="+entries.size());
  }finally{dc.dispose();}
 }
}
