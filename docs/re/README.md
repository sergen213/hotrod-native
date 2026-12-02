# Reverse-engineering notes

Findings about the original Windows release (v1.0, binaries dated 2003-07-29/30). Every claim cites the
function or data address in the original binary that implements it; open questions are marked UNKNOWN.

| File | Topic |
|---|---|
| [cmx.md](cmx.md) | CMX model chunk stream (Cine scene graph, meshes, materials, keyframes) |
| [levels.md](levels.md) | LVL tracks, PKG particle packages, Ipion collision, Thumbs.db |
| [ui.md](ui.md), [screens/](screens/) | menu framework, REF/HIT maps, font, every screen |
| [game.md](game.md) | career, calendar, events, respect/map tiers, Hot Rod Tour, covers |
| [economy.md](economy.md) | prices, selling, wear, lots, bets, fees, prizes, RNG call order |
| [data.md](data.md) | file lookup order, tokenizer, every config key |
| [roster.md](roster.md) | vehicle roster and add-on status |
| [race.md](race.md) | race rules, tree, timing, AI, results |
| [physics.md](physics.md) | vehicle model (HotRod.exe cpVehiclePhysics over Ipion), calibration vs original |
| [audio.md](audio.md) | CineSound mixing, engine sound model, music/voice |
| [input.md](input.md) | DirectInput actions, analog math, controller types |
| [save.md](save.md) | profile/settings/hiscore file formats |
| [multiplayer.md](multiplayer.md) | DirectPlay 4 protocol, GameSpy, native LAN protocol |
| [strings.md](strings.md) | on-screen strings by screen |
| [reference-harness.md](reference-harness.md) | running the original under Wine/DXVK for reference captures, apitrace render state |
| [symbols.md](symbols.md) | names for the original functions/globals, the CSVs and how to apply them in Ghidra |

## Tooling

- Ghidra 12 dumps: `tools/ghidra/scripts/DumpAll.py` (functions/strings/imports/exports/decompilation per binary into
  `analysis/decomp/<Binary>/`), `DecompAt.py`, `DecompVtableTargets.py` (vtable-only functions). Example:
  `$GHIDRA_VENV/bin/python -m pyghidra --project-path ghidra --project-name HotRod _orig/game/HotRod.exe tools/ghidra/scripts/DumpAll.py $PWD/analysis/decomp/HotRod`
- Names: `tools/ghidra/symbols/<Binary>.csv`, applied with `tools/ghidra/scripts/ApplySymbols.py` before dumping
  ([symbols.md](symbols.md)).
- Format dumpers: `cmxdump`, `lvldump`, `hrtool`; physics reference model `tools/physref/physref.py`.
- Reference captures: `tools/wine-reference/` (private compositor, input helper, timing runs), `tools/refcompare/`.

`analysis/` and `_orig/` are gitignored: they hold proprietary data and raw decompiler output.
