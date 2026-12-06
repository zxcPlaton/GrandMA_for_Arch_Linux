import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.symbol.*;
import java.io.*;
public class Xrefs extends GhidraScript {
  public void run() throws Exception {
    String[] a=getScriptArgs();
    PrintWriter out=new PrintWriter(new FileWriter(a[0]));
    long addr=Long.parseLong(a[1].replace("0x",""),16);
    Address target=toAddr(addr);
    ReferenceIterator it=currentProgram.getReferenceManager().getReferencesTo(target);
    int n=0;
    while(it.hasNext() && n<60){
      Reference r=it.next();
      Address from=r.getFromAddress();
      var f=currentProgram.getFunctionManager().getFunctionContaining(from);
      out.println("from 0x"+from+" type="+r.getReferenceType()+" in "+(f==null?"<none>":"0x"+f.getEntryPoint()));
      n++;
    }
    out.println("total listed "+n);
    out.close();
  }
}
