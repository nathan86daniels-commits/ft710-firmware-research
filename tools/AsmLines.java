// AsmLines.java: args = startAddr "line1|line2|..." ; assembles each line (no patching) and prints the bytes.
import ghidra.app.script.GhidraScript;
import ghidra.app.plugin.assembler.*;
import ghidra.program.model.address.Address;
public class AsmLines extends GhidraScript {
    public void run() throws Exception {
        String[] a = getScriptArgs();
        Assembler asm = Assemblers.getAssembler(currentProgram);
        Address at = toAddr(a[0]);
        StringBuilder all = new StringBuilder();
        for (String line : a[1].split("~")) {
            byte[] b;
            if (line.trim().startsWith("RAW ")) { String h = line.trim().substring(4).replace(" ", ""); b = new byte[h.length() / 2];
                for (int i = 0; i < b.length; i++) b[i] = (byte) Integer.parseInt(h.substring(2 * i, 2 * i + 2), 16); }
            else b = asm.assembleLine(at, line.trim());
            StringBuilder hx = new StringBuilder();
            for (byte x : b) hx.append(String.format("%02X", x & 0xFF));
            println("ASM " + at + ": " + String.format("%-20s", hx) + line.trim());
            all.append(hx);
            at = at.add(b.length);
        }
        println("ALLBYTES " + all);
    }
}
