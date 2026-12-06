// @category Research
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
public class DecompileAt extends GhidraScript {
 public void run() throws Exception {
  String[] args=getScriptArgs();if(args.length<2)throw new IllegalArgumentException("Output and function addresses required");
  DecompInterface dc=new DecompInterface();
  try(PrintWriter out=new PrintWriter(new FileWriter(args[0]))) {
   dc.openProgram(currentProgram);out.println("Program: "+currentProgram.getName());
   for(int i=1;i<args.length;i++) {
    Function f=currentProgram.getFunctionManager().getFunctionContaining(toAddr(args[i]));
    out.println("FUNCTION "+args[i]);if(f==null){out.println("No recovered function");continue;}
    int references=0;
    for(Reference r:currentProgram.getReferenceManager().getReferencesTo(f.getEntryPoint())) {
     if(references++<20)out.println("Incoming reference: "+r.getFromAddress());
    }
    out.println("Total incoming references: "+references);
    DecompileResults result=dc.decompileFunction(f,30,monitor);
    if(result.decompileCompleted())out.println(result.getDecompiledFunction().getC());else out.println("Incomplete: "+result.getErrorMessage());
   }
  }finally{dc.dispose();}
 }
}
