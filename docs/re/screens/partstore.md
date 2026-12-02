# Parts store "Parts Palace" (screen 0x11)

Class vtable vt_PartStoreMenu `0x479c9c` (plain cpMenu).

| slot | role | address |
|---|---|---|
| ctor | PartStore_Ctor (0x448d30) | paths; `sel(+0x384) = -1` |
| 0 | dtor | PartStore_ScalarDtor (0x448e40) (→ PartStore_Dtor (0x448e60)) |
| 1 | hover | PartStore_Hover (0x4498a0) (default hover + auto-repeat scroll arrows) |
| 2 | drawStatics | PartStore_DrawStatics (0x449060) (lists, prices, selection, cash, popups) |
| 3 | click | PartStore_OnClick (0x449a60) |
| 5 | update | PartStore_Update (0x44a3f0) (popup answer → buy, Esc) |
| 6 | enter | PartStore_Enter (0x44a090) |
| 7, 8, 9 | – | no-op |
| helper | | PartStore_OnBack (0x44a8e0) back |

Entry: only from the garage PARTS STORE button (Garage_OnClick (0x43d360), rid 29).

Data: part catalog `g_PartsDb` (0x4a0c18) (parts loaded by cpParts::load (0x45c0f0); vector `g_PartsDbRecordsBegin (0x4a0c20)..c24`, 0xf0-byte part records, layout in garage.md). Cash `g_ProfileMoney` (0x4a0c64).

## 2. Art

Backdrop `menu\partstore\parts_background.jpg`. `PARTS_REF.REF` 39 records, `PARTS_HIT.HIT` 23 records.
Unused: `parts_voicetip_roll.jpg` (32x32).

## 3. Elements

| idx | registration | image | rid | pick | blend |
|---|---|---|---|---|---|
| 0 | static | generic\voicetip.jpg | 0 | – | 0 |
| 1 | static | generic\garage_select.tga | 2 (overwritten) | – | 1 |
| 2 | popup | partstore\parts_nomoney_popup.JPG, flag +0x3c4, OK, (212,194) | | | |
| 3 | popup | partstore\parts_areyousure_popup.JPG, flag +0x3c8, Yes/No, (212,194) | | | |
| 4… | static ×N | part icons, list Parts_GetIconPaths (0x45da50)(&catalog); catalog part i gets +0x70 = 4+i | 0 (overwritten) | – | 0 |
| then | rollovers | parts_body_uparrow.jpg rid 7 / 0xf0; parts_body_dnarrow.jpg rid 22 / 0xcc; parts_chassis_uparrow.jpg rid 8 / 0xe8; parts_chassis_dnarrow.jpg rid 23 / 0xc4; parts_engine_uparrow.jpg rid 9 / 0xe0; parts_engine_dnarrow.jpg rid 24 / 0xbc; parts_back_roll.jpg rid 37 / 0xac; generic\voicetip_roll.jpg rid 0 / 0xa8 | | | 0 |

All rids:

| rid | rect | use |
|---|---|---|
| 0 | 663,36,717,90 | voice-tip photo / rollover (key 0xa8) |
| 1,10,16,25,31 | x 16–70, y 217/277/337/397/457, 55x55 | BODY column icons, rows 0–4 |
| 2,11,17,26,32 | x 76–223, same rows, 148x55 | BODY column text boxes |
| 3,12,18,27,33 | x 285–339 | CHASSIS icons |
| 4,13,19,28,34 | x 345–492 | CHASSIS text |
| 5,14,20,29,35 | x 553–607 | ENGINE icons |
| 6,15,21,30,36 | x 613–760 | ENGINE text |
| 7 / 22 | 227,271,261,362 / 227,365,261,456 | body up / down arrows |
| 8 / 23 | 497,271,531,362 / 497,365,531,456 | chassis up / down |
| 9 / 24 | 764,271,798,362 / 764,365,798,456 | engine up / down |
| 37 | 32,528,129,567 | Back |
| 38 | 600,557,773,584 | "Your Money!" cash box |

Row HIT rects cover icon+text (e.g. body row 0 = 16,217,223,271). Row keys → selection index (`column·5 + row`):

| column | rows 0..4 keys | list (category) | scroll field |
|---|---|---|---|
| 0 BODY | 0xff, 0xf4, 0xdc, 0xd0, 0xb8 | `+0x394` (begin +0x398, end +0x39c), category 1 | `+0x388` |
| 1 CHASSIS | 0xfc, 0xec, 0xd8, 0xc8, 0xb4 | `+0x3a4` (+0x3a8/+0x3ac), category 2 | `+0x38c` |
| 2 ENGINE | 0xf8, 0xe4, 0xd4, 0xc0, 0xb0 | `+0x3b4` (+0x3b8/+0x3bc), category 0 | `+0x390` |

Lists are rebuilt on every enter from the catalog in catalog order, split by part +0x38.

## 4. Buttons / actions (click PartStore_OnClick (0x449a60))

Ignored while a popup flag is set.
- Row key, index `k`: if `k ≠ sel` → `sel = k` (first click selects). If `k == sel` (second click on the same row; there is no time limit) → purchase attempt on item `scroll(column) + k%5` of that column:
  - part's slot id (+0x28) is `BODY_00` (paint) or `BODY_04` (decals) → switch to 0x10 (paint shop), no popup.
  - PART_COST (+0x44) > cash → no-money popup, `sel = -1`.
  - else → are-you-sure popup.
- rid 0 → play 0x19. rid 37 (Back) → PartStore_OnBack (0x44a8e0): stop 0x19, switch 0x0c.
- Arrow clicks do nothing in click; scrolling is done by hover (§8).

Selecting/buying a row beyond the end of a short list is not checked (UNKNOWN behaviour; the highlight is drawn on the empty row).

## 5. Text (drawStatics)

Per visible item (rows `scroll … scroll+4`, stopping at the list end), at the row's text rid R:
- PART_NAME (+0x1c) at (R.x0+4, R.y0+4), small font **+0xb8** (Ui_DrawTextfSmall (0x4565e0)), `%s`.
- `$%d` of PART_COST (+0x44) at (R.x0+4, R.y0+16), font +0xb8.

Cash: `$%d` of `g_ProfileMoney` (0x4a0c64) at (REF[38].x0+4, REF[38].y0+4), font +0xb4.

## 6. Dynamic images (drawStatics PartStore_DrawStatics (0x449060), order)

1. voicetip.jpg at REF[0].
2. Each visible item's icon element: its rid is set to the row's icon rid (body {1,10,16,25,31}, chassis {3,12,18,27,33}, engine {5,14,20,29,35}) and drawn opaque; text as §5. Body column first, then chassis, then engine.
3. If `sel ≥ 0`: `garage_select.tga` (alpha) at the icon rid of row `sel%5` in column `sel/5` (column 1 → chassis, 2 → engine, anything else → body).
4. Cash text, popups cpMenu::drawPopup (0x430f00), default statics.

## 7. Popups (update PartStore_Update (0x44a3f0))

| popup | YES | NO |
|---|---|---|
| no money (OK) | dismiss | – |
| are you sure (Yes/No) | copy the selected item (same column/scroll/row lookup), Career_BuyPart (0x460f40)(&career, part): fails if cash < cost or cost < 0; else cash −= PART_COST and the part is appended to the shelf (career+0x234). `sel = -1` | nothing (`sel` kept) |

Both at (212,194).

## 8. Keys, timers

- update: Esc (DIK 1) when no popup answer → PartStore_OnBack (0x44a8e0) (→ garage).
- hover PartStore_Hover (0x4498a0) (only without an active popup), auto-repeat for the arrows: timer `+0x3d0` (double). Left button up → timer = 0.3. Button held → timer += dt; when timer > 0.15 it resets to 0 and, for the hovered key:
  0xf0 body up / 0xe8 chassis up / 0xe0 engine up → scroll−1 if > 0;
  0xcc body down / 0xc4 chassis down / 0xbc engine down → scroll+1 if scroll+5 < list count.
  So a press steps once immediately, then once per > 0.15 s while held over an arrow (any key: the timer runs while the button is held anywhere). Then default hover.
- Enter PartStore_Enter (0x44a090): scrolls = 0, popup flags = 0, timer = 0; lists rebuilt. `sel` is **not** reset (keeps the last value; −1 after a purchase or no-money).

## 9. Sound

0x19 Parts_Store.ogg once per profile (flag in profile +0x15c, save.md) on enter (flag `g_VoiceTipPlayed_PartsStore` (0x4a0dd0), not during pre-load); voicetip button; stopped by Back/Esc.

## 10. UNKNOWN

- Whether the catalog contains every part or only purchasable ones (cpParts::load (0x45c0f0) / Parts_GetIconPaths (0x45da50) owned by the parts loader docs).
- Purchase of an out-of-range row (reads past the list).
