# Skill Tab Layout 0.3.0

Puts every extra skill tab, the SkillTab4 pages 4-126 that skill page mods add, in one column of
tab plates at the right edge of the screen, beside the skill tree. The tabs run **top to bottom,
grouped per skill tree**: the pages behind the left stock tab first, then the middle one, then the
right one, with a gap between trees. Each class gets as many slots as it has pages. When a class
has more than fit at full size, **its column scrolls** (needs SkillTab4 0.13.0+): 11 full-size
tabs at a time. Drag the column up or down with the left or middle mouse button, or use the arrow
keys, Page Up / Page Down or the mouse wheel. The older **Shrink** option makes the plates and
their text shrink until all of them fit instead.

Pages bigger than 3 x 6 (skilldesc `SkillColumn` above 3 or `SkillRow` above 6) scroll the same
way: drag the page from beside its icons (or with the middle button from anywhere), or use the
arrow keys, Home / End or the wheel. That is SkillTab4's work; this mod adds small grey arrows
that show where a page or the column goes on. They are pictures, not buttons.

0.2.0 had arrow buttons instead. They never worked: the game rejects their click message when it
loads the layout (seen in `d2rloader.log` on 2026-11-18). 0.3.0 takes them out.

It works for any page mod, not only these. It reads which class uses which page from `skills.txt`
and `skilldesc.txt`, and moves the `Tab<N>` / `TextTab<N>` widgets the page mods put in
`global\ui\layouts\skillstreepanelhd.json`.

**Status:** 0.3.0 built and tested offline (layout test, harness with all page mods, preview).
0.2.0 was installed in the game on 2026-11-18, where only the arrow buttons' failure was looked
at; whether the column and the plates look right in game is still open.

## Install

1. Put **Skill Tab Layout LAST** in the D2RMM mod list, after every mod that adds skill pages. A
   page mod below it keeps its own label position.
2. Needs **SkillTab4 0.8.0+**. It hides the plates of the pages a class does not have. With an
   older SkillTab4, every class sees every page's empty plate. Scrolling needs **SkillTab4
   0.13.0+**: with an older one nothing scrolls and the grey arrows always show, so use
   **Shrink** and turn "Show where there is more" off.

## What one class sees

![Druid](dev/preview_druid.png)

Druid with the six installed Druid pages, Quill Rat open. The previews are made from the real mod
output with the game's own sprites (`dev\preview.py`); only the font is a stand-in.

| Size | Tabs per class |
|---|---|
| Full (174 x 82 plate, 22 pt) | up to 11: 5 above the hinge, 6 below |
| Shrunk | 12 at 87.5 %, 16 at 70 %, 20 at 57.5 % (13 pt; `dev\preview_20_pages.png`), 34 at 32.5 % |
| Too many | about 40 or more: the install stops with a message to use "Keep" |

- **Where:** the right panel ends 232 px (at 2160p) before the screen's right edge. The column
  sits in that strip, from the stock tabs' top line down, skipping the panel hinge (y 630-927).
- **Plates:** the game's waypoint tab, the unlit frame on every tab and the lit frame (with the
  blue gem) on the open page. The unlit plate is a widget `TabPlate<N>`, drawn under the tabs. The
  lit one is a child of `Tab<N>`, which the game draws only while that page is open.
- **Pages several classes share** (a mod giving every class a page behind the same tree) sit at
  the top for all of them, at full size whenever the most crowded class still fits its own pages
  below. A crowded class shrinks only its own pages.
- **Large Font mode** scales the panel 1.16 and pushes it to the screen edge, so there is no
  strip. Every position is a profile variable (`$SkillTabPlate<N>`, `$SkillTabClick<N>`,
  `$SkillTabText<N>`, `$SkillTabStyle<N>`, `$SkillTabPlateSprite`). `_profilehd.json` gets the
  column. `_profilelv.json` gets the spot the page's own mod chose, with no plate.

## Scrolling (0.3.0)

![Scrolled column](dev/preview_scroll_5.png)

A made-up Paladin with 20 extra pages, column scrolled down 5, with all four page pictures drawn
for illustration (in game each shows only when the open page can move that way).

- **Column:** 11 slots, 5 above the hinge and 6 below, without gaps between trees. A grey arrow
  above the first slot (y 91) and one below the last (y 1465) show that the column goes on. A
  class that fits (up to 11 tabs) keeps the normal layout, with gaps between trees.
- **Scrolling it** (SkillTab4 0.13.0): drag with the left or middle button (one tab per tab
  height), arrow keys up / down (when the mouse is over the column, or the open page has no more
  rows), Page Up / Page Down (three tabs), or the wheel over the column. A press on a tab that
  does not move is still a click and opens the page when the button comes up.
- **Table for SkillTab4:** `global\excel[\base]\d2rloader\skilltab4\tabcolumn.txt`, one row per
  page of a scrolling class (`kind` 1, `class` 0-7, `page`, `order`) and per slot (`kind` 2,
  `order` = slot, `x` / `y` of the click area). SkillTab4 moves each page's click area, label,
  plate and lit plate into its slot and parks the rest; it skips pages not at the slots' x, which
  is how Large Font mode stays as it is.
- **Pages shared by classes** are listed first in each sharing class's column.
- **The grey arrows** (`SkillTabsMoreUp` / `Down`, `SkillPageMoreUp` / `Down` / `Left` / `Right`,
  plain ImageWidgets): the disabled frame of the stash page arrows for left / right, and of the
  same arrows turned a quarter for up / down (`hd\global\ui\skilltab4\scrollup` / `scrolldown`,
  HD and low-end, made by `dev\build_arrows.py` from the game's files). On the tree: up at x 1020
  y 296, down at x 1020 y 1257 (right edge), left at x 253 y 1323 and right at x 842 y 1323
  (under the bottom row).
- **Classless Pages** puts its own tabs in its own grid, so they are not in this column.

## Options

| Option | Default | What |
|---|---|---|
| Where the extra tabs go | Right edge | Right edge: the column above. Keep: every label stays where its mod put it. |
| Order of the tabs | By parent tab | By parent tab, left tab first (top to bottom per skill tree), or by page number. |
| When a class has too many tabs | Scroll | Scroll: 11 full-size tabs, moved by drag, arrow keys or wheel (SkillTab4 0.13.0+). Shrink: the 0.1.0 behaviour (down to 30%, about 40 tabs at most). |
| Show where there is more | on | The grey arrows on the tree and at the ends of the column (SkillTab4 0.13.0+ shows each only while there is more that way). |
| Tab plates | on | Off: text only (hard to read over the game world). |
| Testing: log the layout | off | Writes every class's tabs (page, tree, position, size) to the D2RMM log. |

## Checks (offline)

- `node dev\test_layout.js`: runs `mod.js` with a mock D2RMM for one class with 1-34 pages, the
  installed mix, two kinds of shared pages and a Rebirth-style case (3 pages shared by all 8
  classes plus a 14-page Druid). It checks the following:
  - every plate is in the strip and above or below the hinge;
  - no two tabs of a class overlap;
  - tabs run top to bottom per tree;
  - the click area is the plate and the label stays inside it;
  - full size whenever it fits;
  - the Large Font fallback;
  - plates are drawn under the tabs;
  - "Keep" and plates off;
  - a clear error past the limit.

  `--dump <folder> <n>` writes one case for `preview.py`.
- The toolkit's `ModHarness.js` checks the tab labels of every class (overlap, hinge, tree
  picture, stock tabs, screen edge, text fit). With all 12 installed page mods and this one last:
  no problems.

## Test plan (in game)

1. Plugins tab: SkillTab4 shows 0.8.0 and is ticked. Skill Tab Layout is last in the mod list.
   Install.
2. A Druid with the Druid page mods: the skill tree shows a column of plates to the right of the
   panel. Natural Disasters and Weather Magic sit at the top, then Quill Rat, Giant Raven and
   Wild Boar, then Venom Calling below the hinge.
3. Click each plate. It opens the page, its plate lights up, and the label turns the active
   colour. Clicking a stock tab goes back.
4. **Clicks outside the panel:** check that clicking a plate does not also make the character
   walk. If it does, report it; the fix is a click catcher under the column.
5. Another class (Warlock, Sorceress): only its own plates, no empty ones.
6. Large Font mode on (Options): the labels are back at their mods' own places, without plates.
7. A different resolution or aspect ratio (window mode): the column stays at the screen's right
   edge.
8. Untested in game: the `scale` on a shrunk plate. If shrunk plates draw at full size, report it.
9. Scrolling (SkillTab4 0.13.0): a class with more than 11 tabs shows 11 and a grey arrow under
   them. Dragging the column up brings the next tabs in and a grey arrow appears above; a click
   on a tab still opens it. Re-opening the panel scrolls the open page into view. Pages bigger
   than 3 x 6: see the SkillTab4 README's test plan.
10. `d2rloader.log` has no assertion that names `SkillTab4Message`.

## Files

| Path | What |
|---|---|
| `mod.js`, `mod.json` | The mod |
| `dev\test_layout.js` | Offline layout test |
| `dev\preview.py` | Draws what one class sees, from a harness `--out` folder |
| `dev\preview_druid.png`, `dev\preview_warlock.png`, `dev\preview_20_pages.png` | Previews |
| `dev\preview_scroll_5.png` | Scrolling column preview (`node dev\test_layout.js --dump <folder> 20 scroll`, then `preview.py ... --cls 3 --scroll 5 --page-arrows SkillPageMoreUp,...`) |
| `dev\build_arrows.py`, `hd\global\ui\skilltab4\` | The turned up / down arrows the grey pictures use |
