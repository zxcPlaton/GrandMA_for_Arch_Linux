// @category Research
// Static metadata recovery. Never executes target constructors.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.pcode.*;
import ghidra.program.model.data.Undefined8DataType;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.regex.*;
public class PropertySchemaReport extends GhidraScript {
 private DecompInterface dc;
 private PrintWriter bodies;
 private final Map<Long,HighFunction> functions=new HashMap<>();
 private boolean verifiedIdentityStub=false;
 private PcodeOp cause(PcodeOp op){
  if(!(op instanceof PcodeOpAST)||op.getOpcode()!=PcodeOp.INDIRECT)return null;
  Iterator<? extends PcodeOp> block=((PcodeOpAST)op).getParent().getIterator();
  long reference=op.getInput(1).getOffset();
  while(block.hasNext()){PcodeOp candidate=block.next();if(candidate.getSeqnum().getTime()==reference)return candidate;}
  return null;
 }
 private boolean preservedByIdentityCall(PcodeOp op,Varnode output){
  if(!verifiedIdentityStub)return false;
  if(output.isRegister()&&output.getOffset()<8)return false; // RAX aliases are modified.
  PcodeOp event=cause(op);
  return event!=null&&event.getOpcode()==PcodeOp.CALL&&event.getInput(0).getOffset()==0x14019f3e0L;
 }
 private Long value(Varnode v,Long[] args,int depth){
  if(v==null||depth>128)return null;if(v.isConstant())return v.getOffset();
  PcodeOp op=v.getDef();
  if(op==null){
   if(v.getHigh() instanceof HighParam){int slot=((HighParam)v.getHigh()).getSlot();return slot<args.length?args[slot]:null;}
   return null;
  }
  int code=op.getOpcode();
  if(code==PcodeOp.COPY||code==PcodeOp.CAST||code==PcodeOp.INT_ZEXT)return value(op.getInput(0),args,depth+1);
  if(code==PcodeOp.INDIRECT){
   if(preservedByIdentityCall(op,v))return value(op.getInput(0),args,depth+1);
   PcodeOp event=cause(op);
   // These property constructors write only their destination descriptor and its
   // owned dynamic data. Preserve other static descriptors, not caller-save registers.
   if(event!=null&&event.getOpcode()==PcodeOp.CALL&&v.isAddress()&&event.getNumInputs()>1){
    long callee=event.getInput(0).getOffset();Long destination=value(event.getInput(1),args,depth+1);
    if(callee>=0x14032edf0L&&callee<=0x14032fc20L&&destination!=null&&
      (v.getOffset()+v.getSize()<=destination||v.getOffset()>=destination+0x90))return value(op.getInput(0),args,depth+1);
   }
   if(event!=null&&event.getOpcode()==PcodeOp.STORE&&v.isAddress()){
    Long address=value(event.getInput(1),args,depth+1);
    if(address!=null&&v.getOffset()>=address&&v.getOffset()-address+v.getSize()<=event.getInput(2).getSize()){
     Long data=value(event.getInput(2),args,depth+1);long shift=(v.getOffset()-address)*8;
     return data==null||shift>=64?null:data>>>shift;
    }
   }
  }
  if(code==PcodeOp.PTRSUB||code==PcodeOp.INT_ADD||code==PcodeOp.INT_SUB||code==PcodeOp.INT_MULT){
   Long a=value(op.getInput(0),args,depth+1),b=value(op.getInput(1),args,depth+1);
   if(a==null||b==null)return null;if(code==PcodeOp.INT_SUB)return a-b;if(code==PcodeOp.INT_MULT)return a*b;return a+b;
  }
  if(code==PcodeOp.SUBPIECE){Long a=value(op.getInput(0),args,depth+1),b=value(op.getInput(1),args,depth+1);return a==null||b==null||b>=8?null:a>>>(b*8);}
  if(code==PcodeOp.INT_SEXT){Long a=value(op.getInput(0),args,depth+1);int shift=64-op.getInput(0).getSize()*8;return a==null?null:(a<<shift)>>shift;}
  if(code==PcodeOp.INT_OR||code==PcodeOp.INT_AND||code==PcodeOp.INT_XOR){
   Long a=value(op.getInput(0),args,depth+1),b=value(op.getInput(1),args,depth+1);if(a==null||b==null)return null;
   if(code==PcodeOp.INT_OR)return a|b;if(code==PcodeOp.INT_AND)return a&b;return a^b;
  }
  if(code==PcodeOp.PTRADD){
   Long a=value(op.getInput(0),args,depth+1),b=value(op.getInput(1),args,depth+1),c=value(op.getInput(2),args,depth+1);
   return a==null||b==null||c==null?null:a+b*c;
  }
  return null;
 }
 private HighFunction high(long entry)throws Exception{
  if(functions.containsKey(entry))return functions.get(entry);
  Function f=currentProgram.getFunctionManager().getFunctionAt(toAddr(entry));
  if(f==null){functions.put(entry,null);return null;}
  DecompileResults r=dc.decompileFunction(f,8,monitor);
  HighFunction h=r.decompileCompleted()?r.getHighFunction():null;functions.put(entry,h);
  bodies.println("FUNCTION "+Long.toHexString(entry));bodies.println(h==null?r.getErrorMessage():r.getDecompiledFunction().getC());return h;
 }
 private void put(Map<Long,Integer> memory,long address,Long val,int width){
  if(val==null||width>8)return;
  for(int i=0;i<width;i++)memory.put(address+i,(int)(val>>>(8*i))&255);
 }
 private Long get(Map<Long,Integer> memory,long address,int width){
  long value=0;for(int i=0;i<width;i++){Integer b=memory.get(address+i);if(b==null)return null;value|=(long)b<<(8*i);}return value;
 }
 private void constants(long entry,Long[] args,Map<Long,Integer> memory,int depth)throws Exception{
  if(depth>5)return;
  // Direct mapping established from 14032fc20. Only its unconditional core stores are modelled.
  if(entry==0x14032fc20L){
   if(args.length!=15||args[0]==null)return;
   int[] offsets={0,4,8,16,48,56,64,68,112,124,136};
   int[] indices={1,2,3,4,8,9,10,11,13,14,5};
   int[] widths={4,4,4,8,4,8,4,4,8,4,8};
   for(int i=0;i<offsets.length;i++)put(memory,args[0]+offsets[i],args[indices[i]],widths[i]);return;
  }
  HighFunction h=high(entry);if(h==null)return;
  Iterator<PcodeOpAST> ops=h.getPcodeOps();
  while(ops.hasNext()){
   PcodeOpAST op=ops.next();int code=op.getOpcode();
   if(code==PcodeOp.CALL){
    long callee=op.getInput(0).getOffset();
    if(callee>=0x14032edf0L&&callee<=0x14032fc20L){
     Long[] call=new Long[op.getNumInputs()-1];for(int i=0;i<call.length;i++)call[i]=value(op.getInput(i+1),args,0);
     constants(callee,call,memory,depth+1);
    }
   }
   Varnode output=op.getOutput();
   if(output!=null&&output.isAddress())put(memory,output.getOffset(),value(output,args,0),output.getSize());
   if(code==PcodeOp.STORE){Long address=value(op.getInput(1),args,0);if(address!=null)put(memory,address,value(op.getInput(2),args,0),op.getInput(2).getSize());}
  }
 }
 private static class Recovery {Map<Long,Integer> memory;long initializer;Recovery(Map<Long,Integer> m,long i){memory=m;initializer=i;}}
 private Recovery recover(long property)throws Exception{
  Set<Long> candidates=new TreeSet<>();
  for(long field:new long[]{property,property+4,property+16}){
   for(Reference ref:currentProgram.getReferenceManager().getReferencesTo(toAddr(field))){
    Function f=currentProgram.getFunctionManager().getFunctionContaining(ref.getFromAddress());if(f!=null)candidates.add(f.getEntryPoint().getOffset());
   }
  }
  for(long entry:candidates){
   Map<Long,Integer> memory=new HashMap<>();constants(entry,new Long[0],memory,0);
   Long type=get(memory,property+4,4),name=get(memory,property+16,8);
   if(type!=null&&(type==0xffffffffL||name!=null))return new Recovery(memory,entry);
  }
  return null;
 }
 private String hex(Long x){return x==null?"?":Long.toHexString(x);}
 private String text(Long address){
  if(address==null)return "?";if(address==0)return "";
  try{StringBuilder s=new StringBuilder();for(int i=0;i<512;i++){
   int b=currentProgram.getMemory().getByte(toAddr(address+i))&255;if(b==0)return s.toString();
   if(b<32||b>126)return "?non-ascii";s.append((char)b);
  }}catch(Exception e){return "?unreadable";}return "?unterminated";
 }
 public void run()throws Exception{
  String[] args=getScriptArgs();
  String registry=Files.readString(Path.of(args[1]));String initializers=Files.readString(Path.of(args[1]+".decompiled.txt"));
  Map<Long,Long> arrays=new HashMap<>();
  Matcher m=Pattern.compile("_?DAT_([0-9a-f]+) = (?:&DAT_([0-9a-f]+)|(0));").matcher(initializers);
  while(m.find())arrays.put(Long.parseLong(m.group(1),16),m.group(2)==null?0:Long.parseLong(m.group(2),16));
  dc=new DecompInterface();dc.openProgram(currentProgram);
  long deadline=System.nanoTime()+90_000_000_000L;
  try(PrintWriter out=new PrintWriter(new FileWriter(args[0]));PrintWriter b=new PrintWriter(new FileWriter(args[0]+".decompiled.txt"))){
   bodies=b;
   byte[] stub=new byte[4];currentProgram.getMemory().getBytes(toAddr(0x14019f3e0L),stub);
   verifiedIdentityStub=Arrays.equals(stub,new byte[]{0x48,(byte)0x89,(byte)0xc8,(byte)0xc3})||Arrays.equals(stub,new byte[]{0x48,(byte)0x8b,(byte)0xc1,(byte)0xc3});
   out.println("# identity_stub_bytes="+Arrays.toString(stub)+" verified_preservation="+verifiedIdentityStub);
   out.println("# Static core property metadata only. Type enums, runtime selection and binary order are not established.");
   out.println("class_id\tclass_name\tindex\tproperty\tproperty_id_raw\ttype_raw\tflags_raw\tname\tmember_offset_raw\tinitializer");
   // Sparse Windows ABI parameters were omitted by initial analysis. Both functions
   // read stack +0x28 and +0x38: argument slots 5 and 7, with unused holes.
   for(long entry:new long[]{0x14032f490L,0x14032f5e0L}){
    Function f=currentProgram.getFunctionManager().getFunctionAt(toAddr(entry));
    Variable[] parameters=new Variable[7];
    for(int i=0;i<parameters.length;i++)parameters[i]=new ParameterImpl("param_"+(i+1),Undefined8DataType.dataType,currentProgram);
    f.replaceParameters(Function.FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS,true,SourceType.USER_DEFINED,parameters);
    out.println("# sparse_ABI_signature "+f.getEntryPoint()+" params=7");
   }
   dc.flushCache();
   // Commit the common callee first, then infer wrapper signatures from its full prototype.
   Function base=currentProgram.getFunctionManager().getFunctionAt(toAddr(0x14032fc20L));
   DecompileResults baseResult=dc.decompileFunction(base,8,monitor);
   if(baseResult.decompileCompleted())HighFunctionDBUtil.commitParamsToDatabase(baseResult.getHighFunction(),true,HighFunctionDBUtil.ReturnCommitOption.COMMIT,SourceType.ANALYSIS);
   dc.flushCache();
   FunctionIterator constructors=currentProgram.getFunctionManager().getFunctions(toAddr(0x14032edf0L),true);
   while(constructors.hasNext()){
    Function f=constructors.next();if(f.getEntryPoint().getOffset()>0x14032fc20L)break;
    if(f.getEntryPoint().getOffset()==0x14032f490L||f.getEntryPoint().getOffset()==0x14032f5e0L)continue;
    DecompileResults r=dc.decompileFunction(f,8,monitor);
    if(r.decompileCompleted()&&r.getHighFunction()!=null){
     HighFunctionDBUtil.commitParamsToDatabase(r.getHighFunction(),true,HighFunctionDBUtil.ReturnCommitOption.COMMIT,SourceType.ANALYSIS);
     out.println("# committed_constructor_signature "+f.getEntryPoint()+" params="+f.getParameterCount());
    }
   }
   dc.flushCache();
   int classCount=0,propertyCount=0,unresolved=0;
   for(String line:registry.split("\\R")){
    String[] cells=line.split("\\t");if(cells.length!=7||!cells[2].matches("[1-9][0-9]*"))continue;
    if(System.nanoTime()>deadline){out.println("# deadline_reached before class "+cells[2]);break;}
    long descriptor=Long.parseLong(cells[1],16);Long table=arrays.get(descriptor+0xb8);
    classCount++;
    if(table==null){out.println("# missing_array "+cells[2]+" "+cells[3]);unresolved++;continue;}
    if(table==0){out.println("# empty_array "+cells[2]+" "+cells[3]);continue;}
    Recovery first=recover(table);
    if(first==null){out.println("# missing_initializer "+cells[2]+" "+cells[3]+" table="+hex(table));unresolved++;continue;}
    Map<Long,Integer> selected=first.memory;long initializer=first.initializer;
    boolean terminated=false;
    for(int i=0;i<4096;i++){
     long property=table+(long)i*0x90;Long type=get(selected,property+4,4);
     if(type==null){
      // Some arrays have a separate CRT initializer for each element.
      Recovery additional=recover(property);
      if(additional!=null){selected=additional.memory;initializer=additional.initializer;type=get(selected,property+4,4);}
     }
     if(type!=null&&type==0xffffffffL){terminated=true;break;}
     if(type==null){out.println("# incomplete_array "+cells[2]+" "+cells[3]+" index="+i+" property="+hex(property));unresolved++;break;}
     Long id=get(selected,property,4),flags=get(selected,property+8,4),offset=get(selected,property+56,8);
     String name=text(get(selected,property+16,8));
     out.println(cells[2]+"\t"+cells[3]+"\t"+i+"\t"+hex(property)+"\t"+hex(id)+"\t"+hex(type)+"\t"+hex(flags)+"\t"+name+"\t"+hex(offset)+"\t"+hex(initializer));propertyCount++;
    }
    if(!terminated)out.println("# array_not_confirmed_complete class="+cells[2]);
    out.flush();b.flush();
   }
   out.println("# classes_examined="+classCount+" properties_recovered="+propertyCount+" unresolved_arrays="+unresolved);
  }finally{dc.dispose();}
 }
}
