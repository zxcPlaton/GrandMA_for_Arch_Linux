import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;
import java.io.*;
public class PropsFor extends GhidraScript {
  // Follows field +0xb8 of a class descriptor to its property array and dumps it.
  public void run() throws Exception {
    String[] a=getScriptArgs();
    PrintWriter out=new PrintWriter(new FileWriter(a[0]));
    Memory mem=currentProgram.getMemory();
    long desc=Long.parseLong(a[1].replace("0x",""),16);
    int max=Integer.parseInt(a[2]);
    long arr=mem.getLong(toAddr(desc+0xb8));
    out.println("descriptor 0x"+Long.toHexString(desc)+" propertyArray=0x"+Long.toHexString(arr));
    for(int i=0;i<max && arr!=0;i++){
      long p=arr+i*0x90L;
      Address ad=toAddr(p);
      int id=mem.getInt(ad);
      int typeField=mem.getInt(ad.add(4));
      if(typeField==-1){out.println("["+i+"] terminator");break;}
      long namePtr=mem.getLong(ad.add(0x10));
      long memoff=mem.getLong(ad.add(0x38));
      String name=readName(mem,namePtr);
      out.println("["+i+"] id="+id+" type="+typeField+" memberOff=0x"+Long.toHexString(memoff)+" name="+name);
    }
    out.close();
  }
  String readName(Memory mem,long p) throws Exception {
    if(p==0) return "<null>";
    StringBuilder sb=new StringBuilder();
    Address a=toAddr(p);
    for(int k=0;k<64;k++){byte b=mem.getByte(a.add(k)); if(b==0)break; sb.append((char)(b&0xff));}
    return sb.toString();
  }
}
