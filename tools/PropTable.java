import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import java.io.*;
import java.util.*;
public class PropTable extends GhidraScript {
  // Walks one registration function, pairing each name-pointer store with the
  // next member-offset store in the same descriptor slot.
  public void run() throws Exception {
    String[] a=getScriptArgs();
    PrintWriter out=new PrintWriter(new FileWriter(a[0]));
    Memory mem=currentProgram.getMemory();
    Address start=toAddr(Long.parseLong(a[1].replace("0x",""),16));
    Function f=currentProgram.getFunctionManager().getFunctionContaining(start);
    if(f==null){out.println("no function");out.close();return;}
    long base=Long.parseLong(a[2].replace("0x",""),16);
    long end=base+Long.parseLong(a[3],16);
    // name pointer -> string
    Map<Long,String> nameAt=new TreeMap<>();
    for(long p=base;p<end;p+=1){
      Address ad=toAddr(p);
      try{
        long v=mem.getLong(ad);
        if(v>=0x140000000L && v<0x140000000L+0x2000000L){
          String s=readStr(mem,v);
          if(s!=null && !s.isEmpty()) nameAt.put(p,s);
        }
      }catch(Exception e){}
    }
    for(var e:nameAt.entrySet())
      out.println("nameptr 0x"+Long.toHexString(e.getKey())+" -> \""+e.getValue()+"\"");
    out.close();
  }
  String readStr(Memory mem,long p){
    try{
      StringBuilder sb=new StringBuilder();
      Address a=toAddr(p);
      for(int k=0;k<48;k++){byte b=mem.getByte(a.add(k)); if(b==0)return sb.toString(); sb.append((char)(b&0xff));}
      return null;
    }catch(Exception e){return null;}
  }
}
