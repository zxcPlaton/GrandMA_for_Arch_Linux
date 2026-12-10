import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.mem.*;
import java.io.*;
public class VtSlot extends GhidraScript {
  public void run() throws Exception {
    String[] a = getScriptArgs();
    PrintWriter out = new PrintWriter(new FileWriter(a[0]));
    long base = Long.parseLong(a[1].replace("0x",""),16);
    long slot = Long.parseLong(a[2],16);
    Memory mem = currentProgram.getMemory();
    Address addr = toAddr(base+slot);
    long v = mem.getLong(addr);
    out.println("vtable 0x"+Long.toHexString(base)+" slot 0x"+Long.toHexString(slot)+" -> 0x"+Long.toHexString(v));
    out.close();
  }
}
