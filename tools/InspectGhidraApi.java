// @category Research
import ghidra.app.script.GhidraScript;
import java.io.*;
public class InspectGhidraApi extends GhidraScript {
 public void run() throws Exception {
  String[] args=getScriptArgs();
  try(PrintWriter out=new PrintWriter(new FileWriter(args[0]))){
   for(int i=1;i<args.length;i++){
    Class<?> c=Class.forName(args[i]);out.println("CLASS "+c.getName());
    for(java.lang.reflect.Method method:c.getDeclaredMethods())out.println(method.toString());
    for(Class<?> nested:c.getDeclaredClasses()){
     out.println("NESTED "+nested.getName());if(nested.isEnum())out.println(java.util.Arrays.toString(nested.getEnumConstants()));
    }
   }
  }
 }
}
