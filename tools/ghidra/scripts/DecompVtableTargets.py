# pyghidra script: create functions at every .text address referenced from read-only data
# (vtable slots that Ghidra's auto-analysis left undefined) and decompile them.
# Usage: python -m pyghidra --project-path <proj> --project-name HotRod <exe> DecompVtableTargets.py <out.c> [lo hi]
# Optional lo/hi (hex) restrict the scanned data range (default: whole .rdata).
import sys
from ghidra.app.decompiler import DecompInterface
from ghidra.app.cmd.function import CreateFunctionCmd
from ghidra.util.task import ConsoleTaskMonitor
args = getScriptArgs()
out = args[0]
prog = currentProgram
mem = prog.getMemory(); fm = prog.getFunctionManager(); af = prog.getAddressFactory()
mon = ConsoleTaskMonitor()
text = mem.getBlock(".text"); rdata = mem.getBlock(".rdata")
lo = af.getAddress(args[1]) if len(args) > 2 else rdata.getStart()
hi = af.getAddress(args[2]) if len(args) > 2 else rdata.getEnd()
created = []
a = lo
while a.compareTo(hi) < 0:
    v = mem.getInt(a) & 0xffffffff
    t = af.getDefaultAddressSpace().getAddress(v)
    if text.contains(t) and fm.getFunctionContaining(t) is None:
        if CreateFunctionCmd(t).applyTo(prog, mon):
            created.append(t)
    a = a.add(4)
d = DecompInterface(); d.openProgram(prog)
with open(out, "w") as f:
    for t in sorted(set(created)):
        fn = fm.getFunctionAt(t)
        if fn is None: continue
        r = d.decompileFunction(fn, 120, mon)
        df = r.getDecompiledFunction() if r else None
        f.write("\n// ===== %s %s\n" % (fn.getEntryPoint(), fn.getName()))
        f.write(df.getC() if df else "// DECOMP-FAIL\n")
print("CREATED", len(created))
