import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.mem.Memory;
import java.io.*;
public class DumpProps extends GhidraScript {
  public void run() throws Exception {
    String[] a=getScriptArgs();
    PrintWriter out=new PrintWriter(new FileWriter(a[0]));
    Memory mem=currentProgram.getMemory();
    long array=Long.parseLong(a[1].replace("0x",""),16);
    int max=Integer.parseInt(a[2]);
    for(int i=0;i<max;i++){
      long p=array+i*0x90L;
      Address addr=toAddr(p);
      try{
        int id=mem.getInt(addr);
        int type=mem.getInt(addr.add(4));
        if(type==-1){out.println("["+i+"] terminator type=-1 at 0x"+Long.toHexString(p));break;}
        long namePtr=mem.getLong(addr.add(0x10));
        int flags=mem.getInt(addr.add(4));
        long memoff=mem.getLong(addr.add(0x38));
        String name="<null>";
        if(namePtr!=0){
          name="";
          Address np=toAddr(namePtr);
          for(int k=0;k<64;k++){
            byte b=mem.getByte(np.add(k));
            if(b==0)break;
            name+=(char)(b&0xff);
          }
        }
        out.println("["+i+"] at 0x"+Long.toHexString(p)+" id="+id+" type="+type+" flags=0x"+Integer.toHexString(flags)+" memberOff=0x"+Long.toHexString(memoff)+" name="+name);
      }catch(Exception e){out.println("["+i+"] read error: "+e);break;}
    }
    out.close();
  }
}
