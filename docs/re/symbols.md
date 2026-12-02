# Symbol names for the original binaries

The notes and `src/` comments cite original code by a descriptive name followed by its address, e.g.
`Career_ApplyStreetRaceResult (0x453130)`, `g_ProfileMoney (0x4a0c64)`, `k_NitroTime2 [0x477288]`.
Older revisions used Ghidra auto-names (`FUN_00453130`, `DAT_004a0c64`); grep for the `0x` address instead.

## Files

- `tools/ghidra/symbols/<Binary>.csv`: `address,name,kind,signature,source,note`, one row per address the notes
  cite. `kind` is `func`, `data` (.data/.bss), `rdata` (constants, strings, vtables) or `code` (an address inside a
  function; `note` names the function). `source` is the first doc or source line that describes it. `?` = no name yet.
- `tools/ghidra/scripts/ApplySymbols.py`: applies a CSV to the matching Ghidra project.

## Applying the names

From the repo root, per binary (`HotRod.exe` or `<Name>.dll` from `_orig/game/`):

```sh
$GHIDRA_VENV/bin/python -m pyghidra --skip-analysis --project-path ghidra --project-name HotRod \
    _orig/game/HotRod.exe tools/ghidra/scripts/ApplySymbols.py
$GHIDRA_VENV/bin/python -m pyghidra --skip-analysis --project-path ghidra --project-name HotRod \
    _orig/game/HotRod.exe tools/ghidra/scripts/DumpAll.py $PWD/analysis/decomp/HotRod
```

The script is idempotent. It renames only Ghidra-generated symbols (`FUN_`, `DAT_`, `LAB_`, `PTR_`, `s_`) and
symbols it named itself (their plate comment ends with `[symbols.csv]` and points at the source line); imported,
exported, demangled and hand-made names are kept. It creates a function at a `func` row Ghidra missed (vtable-only
targets) and gives the default name back when a row is changed to `?`. To rename, edit the CSV and re-run.

## Counts

| Binary | named / cited | functions | globals | constants, strings, vtables | cited but unnamed |
|---|---|---|---|---|---|
| HotRod.exe | 847 / 1016 | 476 | 240 | 131 | 169 (mostly addresses inside a function) |
| CineSound.dll | 14 / 14 | 13 | 1 | 0 | 0 |
| dx.dll | 13 / 16 | 13 | 0 | 0 | 3 |
| Cineplay.dll | 5 / 6 | 5 | 0 | 0 | 1 |
| Cine3D.dll, CineCore.dll, CinePhysics.dll, cpD3D8.dll | 1 / 1 each | 1 each | 0 | 0 | 0 |
| CAL3D.dll, CineBSP.dll, cpmemory.dll | no cited addresses | | | | |

Most DLL rows only record the existing exported/demangled name; the new names there are `sndSetPrimaryVolume`,
`sndSetCDVolume`, `SortSoundsByPriority`, `g_VoiceSlotFree` (CineSound), `cpD3D8_extCommand`,
`srCmxField_importBaseTags` (CineCore) and `cpPhyMaterial::cpPhyMaterial`.

## Naming convention

- Real class and method names where the binary gives them: assert/log strings name the source file (`cpCarStats.cpp`,
  `cpVehiclePhysics.cpp`, `cpMenu.cpp`, …), so those functions are `cpCarStats::getMaxSpeed`,
  `cpVehiclePhysics::shiftUp`, `cpMenu::hitTest`. DLL exports keep their own names.
- Otherwise `Subsystem_VerbObject` in the notes' terms: `Career_`, `Race_`, `Hud_`, `Garage_`, `PaintShop_`,
  `PartStore_`, `Shopper_`, `Calendar_`, `Profile_`, `Mp_` (game messages), `Net_` (DirectPlay), `Input_`, `Level_`,
  `Car_`, `Part_`, `Skid_`, `Replay_`, `Video_`. Screen vtable slots use the slot name: `Garage_Enter`,
  `Garage_Update`, `Garage_OnBack`, `PaintShop_DrawStatics`, `PartStore_OnClick`.
- Globals `g_` (`g_RaceType`, `g_ProfileMoney`), constants `k_` (`k_RaceTimeout30`), strings `s_`, vtables `vt_`.
- Struct fields stay offsets with their meaning, e.g. "result state (cpHarleyGame +0x32c)".

## Known doc slip

Earlier notes put the calendar bracket labels in `FUN_00433350`; that address is the calendar destructor
(`Calendar_Dtor`). The labels are in the jump table of `Calendar_DrawStatics (0x433360)`, which Ghidra had not
made a function.
