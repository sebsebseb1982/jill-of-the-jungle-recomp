// Applies symbols listed by tools/analysis/tdinfo.py to an MZ program, then sets DS = DGROUP.
// @category Jill
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.program.model.address.*;
import ghidra.program.model.lang.Register;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.SourceType;
import java.math.BigInteger;
import java.nio.file.*;
import java.util.*;

public class ApplyTdinfo extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        int dgroup = Integer.parseInt(args[1], 16);
        Register ds = currentProgram.getRegister("DS");
        for (MemoryBlock block : currentProgram.getMemory().getBlocks()) {
            if (!block.isInitialized() || block.isOverlay()) continue;
            try {
                currentProgram.getProgramContext().setValue(ds, block.getStart(), block.getEnd(),
                    BigInteger.valueOf(0x1000 + dgroup));
            } catch (Exception e) { println("DS context: " + block.getName() + " " + e); }
        }
        SegmentedAddressSpace space = (SegmentedAddressSpace)
            currentProgram.getAddressFactory().getDefaultAddressSpace();
        int functions = 0, labels = 0;
        for (String line : Files.readAllLines(Paths.get(args[0]))) {
            if (line.startsWith(";")) continue;
            String[] f = line.split("\\s+");
            String[] so = f[0].split(":");
            int seg = Integer.parseInt(so[0], 16), off = Integer.parseInt(so[1], 16);
            String name = f[f.length - 1];
            if (!f[2].equals("class=00") || name.startsWith("class=") || name.startsWith("type=")) continue;
            Address address = space.getAddress(0x1000 + seg, off);
            if (seg == 0 && off == 0) continue;
            if (seg >= dgroup) {
                createLabel(address, name, true, SourceType.IMPORTED);
                labels++;
            } else {
                new DisassembleCommand(address, null, true).applyTo(currentProgram, monitor);
                Function existing = getFunctionAt(address);
                if (existing == null) existing = createFunction(address, name);
                if (existing != null) { existing.setName(name, SourceType.IMPORTED); functions++; }
                else createLabel(address, name, true, SourceType.IMPORTED);
            }
        }
        println("TDINFO applied: functions=" + functions + " labels=" + labels);
    }
}
