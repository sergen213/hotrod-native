# pyghidra script: apply tools/ghidra/symbols/<Binary>.csv names to the open program.
# Usage (from the repo root): python -m pyghidra --skip-analysis --project-path ghidra --project-name <name> \
#            <binary> tools/ghidra/scripts/ApplySymbols.py [csv]
# Idempotent. Only renames default/analysis symbols (FUN_, DAT_, LAB_, s_..., PTR_...) or symbols this script
# named before (their plate comment carries MARK); imported/exported and hand-made names are left alone.
# Rows of kind "code" (addresses inside a function) are skipped; a row renamed to "?" gives back the default name.
# A function Ghidra missed is created at a "func" row's address.
import csv, os, re
from ghidra.program.model.symbol import SourceType, SymbolType, SymbolUtilities
from ghidra.program.model.listing import CodeUnit
from ghidra.app.cmd.function import CreateFunctionCmd
from ghidra.app.cmd.disassemble import DisassembleCommand

MARK = "[symbols.csv]"
AUTO = re.compile(r"^(FUN|DAT|LAB|PTR|SUB|s|u)_")  # Ghidra-generated names; demangled/exported names never match
program = currentProgram
args = getScriptArgs()
stem = os.path.splitext(program.getName())[0]
path = args[0] if args else os.path.join(os.getcwd(), "tools", "ghidra", "symbols", stem + ".csv")
if not os.path.exists(path):
    print("ApplySymbols: no %s, nothing to do" % path)
else:
    st = program.getSymbolTable()
    fm = program.getFunctionManager()
    listing = program.getListing()
    glob = program.getGlobalNamespace()
    stats = dict(renamed=0, same=0, kept=0, missing=0)
    tx = program.startTransaction("ApplySymbols")
    try:
        for row in csv.DictReader(open(path)):
            name, kind = row["name"].strip(), row["kind"]
            if name == "?" and kind != "code":  # withdrawn name: give back the default if we set it
                a = toAddr(row["address"])
                cu = listing.getCodeUnitAt(a)
                fn = fm.getFunctionAt(a)
                plate = (cu.getComment(CodeUnit.PLATE_COMMENT) if cu else None) or ""
                if fn is not None and MARK in plate:
                    fn.setParentNamespace(glob)
                    fn.setName(SymbolUtilities.getDefaultFunctionName(a), SourceType.DEFAULT)
                    cu.setComment(CodeUnit.PLATE_COMMENT, "\n".join(l for l in plate.split("\n") if MARK not in l) or None)
                    stats["renamed"] += 1
                continue
            if name == "?" or kind == "code":
                continue
            addr = toAddr(row["address"])
            ns, leaf = glob, name
            if "::" in name:
                cls, leaf = name.rsplit("::", 1)
                ns = st.getNamespace(cls, glob) or st.createClass(glob, cls, SourceType.USER_DEFINED)
            fn = fm.getFunctionAt(addr)
            if kind == "func" and fn is None:  # Ghidra missed it (e.g. reached only through a vtable)
                DisassembleCommand(addr, None, True).applyTo(program, monitor)
                CreateFunctionCmd(addr).applyTo(program, monitor)
                fn = fm.getFunctionAt(addr)
                if fn is None:
                    print("ApplySymbols: no function at %s (%s)" % (addr, name))
                    stats["missing"] += 1
                    continue
            sym = fn.getSymbol() if fn else st.getPrimarySymbol(addr)
            cu = listing.getCodeUnitAt(addr)
            plate = (cu.getComment(CodeUnit.PLATE_COMMENT) if cu else None) or ""
            if sym is not None and sym.getName() == leaf and sym.getParentNamespace() == ns:
                stats["same"] += 1
            elif sym is None or (sym.getSource() in (SourceType.DEFAULT, SourceType.ANALYSIS)
                                 and AUTO.match(sym.getName())) or MARK in plate:
                if sym is None or sym.isDynamic() or sym.getSymbolType() not in (SymbolType.FUNCTION, SymbolType.LABEL):
                    st.createLabel(addr, leaf, ns, SourceType.USER_DEFINED).setPrimary()
                else:
                    sym.setNameAndNamespace(leaf, ns, SourceType.USER_DEFINED)
                stats["renamed"] += 1
            else:
                stats["kept"] += 1  # user/imported name wins
                continue
            if cu is not None:
                line = "%s: see %s %s" % (name, row["source"], MARK)
                new = "\n".join([l for l in plate.split("\n") if l and MARK not in l] + [line])
                if new != plate:
                    cu.setComment(CodeUnit.PLATE_COMMENT, new)
        # drop classes left empty by a rename (only ones this script could have made)
        for c in list(st.getClassNamespaces()):
            s = c.getSymbol()
            if s.getSource() == SourceType.USER_DEFINED and not st.getChildren(s).hasNext():
                s.delete()
    finally:
        program.endTransaction(tx, True)
    print("ApplySymbols %s: %s" % (stem, stats))
