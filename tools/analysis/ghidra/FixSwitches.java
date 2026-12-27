// Turbo C switches use "jmp cs:[bx+table]" with targets relative to CS. Ghidra resolves them against the
// wrong segment, so every table is read here and recorded as an explicit jump-table override.
// Run after ApplyTdinfo.java and before the auto-analysis.
// @category Jill
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.pcode.JumpTable;
import ghidra.program.model.symbol.*;
import java.util.*;

public class FixSwitches extends GhidraScript {
    @Override
    public void run() throws Exception {
        SegmentedAddressSpace space = (SegmentedAddressSpace)
            currentProgram.getAddressFactory().getDefaultAddressSpace();
        int dense = 0, sparse = 0, failed = 0;
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
            if (!f.getName().startsWith("_")) continue;
            SegmentedAddress entry = (SegmentedAddress) f.getEntryPoint();
            int seg = entry.getSegment();
            Set<Address> done = new HashSet<>();
            boolean progress = true;
            while (progress) {
                progress = false;
                List<Instruction> jumps = new ArrayList<>();
                for (Instruction i : currentProgram.getListing().getInstructions(f.getBody(), true))
                    if (i.getFlowType().isJump() && i.getFlowType().isComputed() && !done.contains(i.getAddress()))
                        jumps.add(i);
                for (Instruction jump : jumps) {
                    done.add(jump.getAddress());
                    byte[] b = jump.getBytes();
                    int count = -1, table = -1, values = -1, base = 0;
                    if (b.length == 5 && (b[0] & 255) == 0x2e && (b[1] & 255) == 0xff && (b[2] & 255) == 0xa7) {
                        table = (b[3] & 255) | (b[4] & 255) << 8;
                        Instruction p = jump;
                        for (int k = 0; k < 6 && p != null && count < 0; k++) {
                            p = getInstructionBefore(p);
                            if (p == null) break;
                            byte[] c = p.getBytes();
                            if (c.length == 3 && (c[0] & 255) == 0x3d) {
                                count = ((c[1] & 255) | (c[2] & 255) << 8) + 1;
                                Instruction q = getInstructionBefore(p);
                                byte[] e = q == null ? new byte[0] : q.getBytes();
                                if (e.length == 3 && (e[0] & 255) == 0x2d) base = (e[1] & 255) | (e[2] & 255) << 8;
                            }
                            if (c.length == 3 && (c[0] & 255) == 0x83 && (c[1] & 255) == 0xfb) count = (c[2] & 255) + 1;
                            if (c.length == 4 && (c[0] & 255) == 0x81 && (c[1] & 255) == 0xfb)
                                count = ((c[2] & 255) | (c[3] & 255) << 8) + 1;
                        }
                        if (count > 0) dense++;
                    } else if ((b[0] & 255) == 0x2e && (b[1] & 255) == 0xff && ((b[2] & 255) == 0x67 || (b[2] & 255) == 0xa7)) {
                        Instruction p = jump;
                        for (int k = 0; k < 12 && p != null && (count < 0 || table < 0); k++) {
                            p = getInstructionBefore(p);
                            if (p == null) break;
                            byte[] c = p.getBytes();
                            if (c.length == 3 && (c[0] & 255) == 0xb9) count = (c[1] & 255) | (c[2] & 255) << 8;
                            if (c.length == 3 && (c[0] & 255) == 0xbb) table = (c[1] & 255) | (c[2] & 255) << 8;
                        }
                        values = table;
                        if (table >= 0) table += b[2] == 0x67 ? b[3] : (b[3] & 255) | (b[4] & 255) << 8;
                        if (count > 0) sparse++;
                    }
                    if (count <= 0 || count > 300 || table < 0) {
                        println("UNRESOLVED " + f.getName() + " " + jump.getAddress() + " " + jump);
                        failed++;
                        continue;
                    }
                    ArrayList<Address> targets = new ArrayList<>();
                    StringBuilder cases = new StringBuilder("SWITCH " + f.getName() + " " + jump.getAddress());
                    for (int k = 0; k < count; k++) {
                        Address target = space.getAddress(seg, getShort(space.getAddress(seg, table + 2 * k)) & 0xffff);
                        targets.add(target);
                        int value = values < 0 ? base + k : getShort(space.getAddress(seg, values + 2 * k)) & 0xffff;
                        cases.append(" ").append(value).append("=").append(target.toString().substring(5));
                        new DisassembleCommand(target, null, true).applyTo(currentProgram, monitor);
                        currentProgram.getReferenceManager().addMemoryReference(jump.getAddress(), target,
                            RefType.COMPUTED_JUMP, SourceType.USER_DEFINED, 0);
                    }
                    CreateFunctionCmd.fixupFunctionBody(currentProgram, f, monitor);
                    new JumpTable(jump.getAddress(), targets, true, 0).writeOverride(f);
                    println(cases.toString());
                    progress = true;
                }
            }
        }
        println("Switches: dense=" + dense + " sparse=" + sparse + " unresolved=" + failed);
    }
}
