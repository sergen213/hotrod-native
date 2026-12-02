# pyghidra script: dump functions, strings, imports/exports and full decompilation.
# Usage: python -m pyghidra --project-path ghidra --project-name <name> <binary> tools/ghidra/scripts/DumpAll.py <outdir>
import os, sys
from ghidra.app.decompiler import DecompInterface
from ghidra.util.task import ConsoleTaskMonitor
program = currentProgram
out = getScriptArgs()[0]
os.makedirs(out, exist_ok=True)
fm = program.getFunctionManager()
ref = program.getReferenceManager()
listing = program.getListing()
st = program.getSymbolTable()
mon = ConsoleTaskMonitor()
with open(os.path.join(out, "functions.tsv"), "w") as f:
    for fn in fm.getFunctions(True):
        n = sum(1 for _ in ref.getReferencesTo(fn.getEntryPoint()))
        f.write("%s\t%s\t%d\t%d\n" % (fn.getEntryPoint(), fn.getName(), fn.getBody().getNumAddresses(), n))
with open(os.path.join(out, "strings.tsv"), "w") as f:
    it = listing.getDefinedData(True)
    for d in it:
        t = d.getDataType().getName().lower()
        if "string" in t or "unicode" in t:
            v = d.getValue()
            xs = ",".join(str(r.getFromAddress()) for r in ref.getReferencesTo(d.getAddress()))
            f.write("%s\t%r\t%s\n" % (d.getAddress(), v, xs))
with open(os.path.join(out, "imports.tsv"), "w") as f:
    for s in st.getExternalSymbols():
        f.write("%s\t%s\n" % (s.getParentNamespace().getName(), s.getName()))
with open(os.path.join(out, "exports.tsv"), "w") as f:
    for a in st.getExternalEntryPointIterator():
        s = st.getPrimarySymbol(a)
        f.write("%s\t%s\n" % (a, s.getName() if s else "?"))
d = DecompInterface(); d.openProgram(program)
with open(os.path.join(out, "decomp.c"), "w") as f:
    for fn in fm.getFunctions(True):
        if fn.isExternal() or fn.isThunk():
            continue
        r = d.decompileFunction(fn, 120, mon)
        df = r.getDecompiledFunction() if r else None
        f.write("\n// ===== %s %s\n" % (fn.getEntryPoint(), fn.getName()))
        f.write(df.getC() if df else "// DECOMP-FAIL\n")
print("DONE", out)
