import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;
import java.io.*;
public class FindStr extends GhidraScript {
  public void run() throws Exception {
    String[] a=getScriptArgs();
    PrintWriter out=new PrintWriter(new FileWriter(a[0]));
    byte[] pat=a[1].getBytes("ISO-8859-1");
    Memory mem=currentProgram.getMemory();
    Address found=mem.findBytes(currentProgram.getMinAddress(),pat,null,true,null);
    int n=0;
    while(found!=null && n<10){
      out.println("hit 0x"+found);
      ReferenceIterator it=currentProgram.getReferenceManager().getReferencesTo(found);
      while(it.hasNext()){
        Reference r=it.next();
        var f=currentProgram.getFunctionManager().getFunctionContaining(r.getFromAddress());
        out.println("   xref from 0x"+r.getFromAddress()+(f==null?"":" func 0x"+f.getEntryPoint()));
      }
      found=mem.findBytes(found.add(1),pat,null,true,null);
      n++;
    }
    out.close();
  }
}
