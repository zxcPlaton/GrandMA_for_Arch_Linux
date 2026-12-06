// @category Research
// Run ONLY with analyzeHeadless -noanalysis -readOnly. This temporarily restores
// verified .ctext bytes in Ghidra memory for selected startup decompilations.
// It does not execute vendor code, patch input files, decode .cdata, disable
// integrity checks, or persist the modified Ghidra program.
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.MemoryBlock;
import java.io.*;
import java.nio.file.*;
import java.security.MessageDigest;
import java.util.*;

public class PreparedStartupBoundary extends GhidraScript {
  public void run() throws Exception {
    String[] args = getScriptArgs();
    if (args.length != 2) throw new IllegalArgumentException("Private prepared .ctext and report path required");
    String sourceHash = "06cd8332f58494bde0e56e2b097993a4ca3cdf02edc0e7acb9607d5cce648924";
    if (!sourceHash.equalsIgnoreCase(currentProgram.getExecutableSHA256())) {
      throw new IllegalStateException("Wrong source program; refusing version-pinned preparation");
    }
    byte[] plain = Files.readAllBytes(Paths.get(args[0]));
    if (plain.length != 23552) throw new IllegalArgumentException("Wrong prepared section length");
    byte[] expected = new byte[32];
    currentProgram.getMemory().getBytes(toAddr("1413a9050"), expected);
    byte[] actual = MessageDigest.getInstance("SHA-256").digest(plain);
    if (!MessageDigest.isEqual(expected, actual)) throw new IllegalArgumentException("Original prepared-section hash mismatch");
    Address begin = toAddr("140c0e000");
    MemoryBlock block = currentProgram.getMemory().getBlock(begin);
    if (block == null || !block.getName().equals(".ctext") || !block.getStart().equals(begin)) {
      throw new IllegalStateException("Unexpected code block");
    }
    int count = (int)Math.min(block.getSize(), plain.length);
    Address end = begin.add(count-1);
    AddressSet region = new AddressSet(begin, end);
    FunctionManager fm = currentProgram.getFunctionManager();
    ArrayList<Address> remove = new ArrayList<>();
    Iterator<Function> existing = fm.getFunctionsOverlapping(region);
    while (existing.hasNext()) remove.add(existing.next().getEntryPoint());
    for (Address a : remove) fm.removeFunction(a);
    currentProgram.getListing().clearCodeUnits(begin, end, false);
    currentProgram.getMemory().setBytes(begin, plain, 0, count);
    String[] entries = {"140c0e000", "140c0e250", "140c0e2d0", "140c123d0"};
    DecompInterface dc = new DecompInterface();
    try (PrintWriter out = new PrintWriter(new FileWriter(args[1]))) {
      out.println("Transient static analysis; vendor code NOT executed; use -readOnly");
      out.println("Source SHA256: " + sourceHash);
      out.println("Original prepared-section SHA256 verified; in-memory bytes: " + count);
      out.println("Removed prior overlapping function definitions: " + remove.size());
      for (String entry : entries) {
        Address a = toAddr(entry);
        DisassembleCommand command = new DisassembleCommand(a, region, true);
        if (!command.applyTo(currentProgram, monitor)) {
          throw new IllegalStateException("Disassembly failed at " + entry + ": " + command.getStatusMsg());
        }
        Function f = createFunction(a, "prepared_startup_" + entry);
        if (f == null) f = fm.getFunctionAt(a);
        if (f == null) throw new IllegalStateException("Function recovery failed at " + entry);
      }
      dc.openProgram(currentProgram);
      for (String entry : entries) {
        Function f = fm.getFunctionAt(toAddr(entry));
        out.println("FUNCTION " + entry);
        DecompileResults result = dc.decompileFunction(f, 30, monitor);
        if (!result.decompileCompleted()) throw new IllegalStateException("Incomplete at " + entry + ": " + result.getErrorMessage());
        out.println(result.getDecompiledFunction().getC());
      }
      out.println("REPORT COMPLETE — function boundaries and semantics remain analysis evidence, not runtime verification");
    } finally { dc.dispose(); }
  }
}
