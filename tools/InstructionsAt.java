// @category Research
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import java.io.*;
public class InstructionsAt extends GhidraScript {
 public void run() throws Exception {
  String[] args=getScriptArgs();
  if(args.length<2)throw new IllegalArgumentException("Output and recovered function addresses required");
  try(PrintWriter out=new PrintWriter(new FileWriter(args[0]))){
   out.println("Program: "+currentProgram.getName()+"; cached disassembly, static only");
   for(int i=1;i<args.length;i++){
    Function f=currentProgram.getFunctionManager().getFunctionContaining(toAddr(args[i]));
    if(f==null){out.println("No recovered function: "+args[i]);continue;}
    out.println("FUNCTION "+f.getEntryPoint());
    InstructionIterator instructions=currentProgram.getListing().getInstructions(f.getBody(),true);
    int count=0;
    while(instructions.hasNext()&&count++<500){
     monitor.checkCancelled();Instruction instruction=instructions.next();
     out.println(instruction.getAddress()+" "+instruction);
    }
    if(instructions.hasNext())out.println("TRUNCATED at 500 instructions");
   }
  }
 }
}
