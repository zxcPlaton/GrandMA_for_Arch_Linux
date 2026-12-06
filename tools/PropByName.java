import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.data.*;
import java.io.*;
public class PropByName extends GhidraScript {
  // Finds string literals containing "fade" / "trigger" and reports code xrefs.
  public void run() throws Exception {
    String[] a=getScriptArgs();
    PrintWriter out=new PrintWriter(new FileWriter(a[0]));
    String[] needles={"fade","Fade","trigger","Trigger","outtime","delay","Delay"};
    DataIterator di=currentProgram.getListing().getDefinedData(true);
    int found=0;
    while(di.hasNext() && found<80){
      Data d=di.next();
      Object v=d.getValue();
      if(!(v instanceof String)) continue;
      String s=(String)v;
      boolean hit=false;
      for(String n:needles) if(s.indexOf(n)>=0){hit=true;break;}
      if(!hit) continue;
      out.println("STRING \""+s+"\" at 0x"+d.getAddress());
      Reference[] refs=getReferencesFrom(d.getAddress());
      for(Reference r:refs){
        var f=currentProgram.getFunctionManager().getFunctionContaining(r.getToAddress());
        out.println("   -> 0x"+r.getToAddress()+(f==null?"":" in 0x"+f.getEntryPoint()));
      }
      found++;
    }
    out.println("strings listed "+found);
    out.close();
  }
}
