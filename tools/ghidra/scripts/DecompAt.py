# pyghidra script: create functions at addresses (e.g. vtable-only targets Ghidra missed) and decompile them.
# Usage: python -m pyghidra --project-path ghidra --project-name <name> <binary> tools/ghidra/scripts/DecompAt.py <outfile> <hexaddr>...
from ghidra.app.decompiler import DecompInterface
from ghidra.app.cmd.function import CreateFunctionCmd
from ghidra.app.cmd.disassemble import DisassembleCommand
from ghidra.util.task import ConsoleTaskMonitor
args = getScriptArgs()
program = currentProgram
fm = program.getFunctionManager()
af = program.getAddressFactory()
mon = ConsoleTaskMonitor()
d = DecompInterface(); d.openProgram(program)
with open(args[0], "w") as f:
    for a in args[1:]:
        addr = af.getAddress(a)
        fn = fm.getFunctionAt(addr)
        if fn is None:
            DisassembleCommand(addr, None, True).applyTo(program, mon)
            CreateFunctionCmd(addr).applyTo(program, mon)
            fn = fm.getFunctionAt(addr)
        if fn is None:
            f.write("\n// ===== %s NOFUNC\n" % a); continue
        r = d.decompileFunction(fn, 120, mon)
        df = r.getDecompiledFunction() if r else None
        f.write("\n// ===== %s %s\n" % (fn.getEntryPoint(), fn.getName()))
        f.write(df.getC() if df else "// DECOMP-FAIL\n")
print("DONE")
