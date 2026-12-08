# sfform.py struct tables held against PluginForge's measured fields

`python ArcaneConduit/tools/pf_layout_check.py --md <this file>`. The builders' tables are now built from PluginForge (`pf_layouts.py`); this page says how the old hand-written tables compare. agree = same offset, size and kind of value. widened = same offset, a whole number of another width (PluginForge's is used). differ = PluginForge reads those bytes as another kind of value. old only = PluginForge has no field there. new only = PluginForge has a field the old table lacked.

| table | record, subrecord | size old / now | agree | widened | differ | old only | new only |
|---|---|---|---|---|---|---|---|
| ALCH_ENIT | ALCH ENIT | 56 / 56 | 4 | 0 | 0 | 0 | 0 |
| AMDL_ANAM | AMDL ANAM | 65 / 65 | 17 | 0 | 0 | 0 | 0 |
| AMMO_DATA | AMMO DATA | 8 / 8 | 2 | 0 | 0 | 0 | 0 |
| AMMO_DNAM | AMMO DNAM | 16 / 16 | 4 | 0 | 0 | 0 | 2 |
| ARMA_DNAM | ARMA DNAM | 13 / 13 | 7 | 0 | 0 | 0 | 0 |
| ARMO_DATA | ARMO DATA | 12 / 12 | 3 | 0 | 0 | 0 | 0 |
| ARMO_FNAM | ARMO FNAM | 8 / 8 | 3 | 0 | 0 | 0 | 0 |
| BOOK_DNAM | BOOK DNAM | 17 / 17 | 5 | 0 | 0 | 0 | 0 |
| BPD2 | BPTD BPD2 | 34 / 34 | 13 | 0 | 0 | 0 | 0 |
| CELL_XCLC | CELL XCLC | 12 / 12 | 3 | 0 | 0 | 0 | 0 |
| CELL_XCLL | CELL XCLL | 108 / 108 | 15 | 0 | 0 | 0 | 11 |
| CSCR | CSTY CSCR | 52 / 52 | 13 | 0 | 0 | 0 | 0 |
| CSCV | CSTY CSCV | 8 / 8 | 2 | 0 | 0 | 0 | 0 |
| CSFL | CSTY CSFL | 32 / 32 | 8 | 0 | 0 | 0 | 0 |
| CSGD | CSTY CSGD | 60 / 60 | 15 | 0 | 0 | 0 | 0 |
| CSLR | CSTY CSLR | 36 / 36 | 9 | 0 | 0 | 0 | 0 |
| CSME | CSTY CSME | 40 / 40 | 10 | 0 | 0 | 0 | 0 |
| CSRA | CSTY CSRA | 24 / 24 | 6 | 0 | 0 | 0 | 0 |
| CSTN | CSTY CSTN | 32 / 32 | 8 | 0 | 0 | 0 | 0 |
| ENCH_ENIT | ENCH ENIT | 27 / 27 | 9 | 0 | 0 | 0 | 0 |
| ENAM | EXPL ENAM | 164 / 164 | 21 | 0 | 0 | 0 | 0 |
| FACT_CRVA | FACT CRVA | 24 / 24 | 11 | 0 | 0 | 0 | 0 |
| FACT_VENV | FACT VENV | 12 / 12 | 6 | 0 | 0 | 0 | 0 |
| OPDS | GBFM OPDS | 80 / 80 | 20 | 0 | 0 | 0 | 0 |
| HAZD_DNAM | HAZD DNAM | 92 / 92 | 13 | 0 | 0 | 0 | 0 |
| IPCT_DATA | IPCT DATA | 24 / 24 | 6 | 1 | 0 | 0 | 0 |
| KEYM_DATA | KEYM DATA | 8 / 8 | 2 | 0 | 0 | 0 | 0 |
| LCTN_DATA | LCTN DATA | 8 / 8 | 5 | 0 | 0 | 0 | 0 |
| LIGH_DAT2 | LIGH DAT2 | 76 / 76 | 21 | 0 | 0 | 0 | 0 |
| MGEF_DATA | MGEF DATA | 136 / 136 | 35 | 0 | 1 | 0 | 0 |
| MISC_DATA | MISC DATA | 8 / 8 | 2 | 0 | 0 | 0 | 0 |
| OBND | MISC OBND | 24 / 24 | 6 | 0 | 0 | 0 | 0 |
| MOVT_SPED | MOVT SPED | 252 / 252 | 6 | 0 | 0 | 0 | 0 |
| ACBS | NPC_ ACBS | 16 / 16 | 7 | 0 | 0 | 0 | 0 |
| AIDT | NPC_ AIDT | 7 / 7 | 7 | 0 | 0 | 0 | 0 |
| NPC_DNAM | NPC_ DNAM | 8 / 8 | 4 | 0 | 0 | 0 | 0 |
| MWGT | NPC_ MWGT | 12 / 12 | 3 | 0 | 0 | 0 | 0 |
| PACK_PKCU | PACK PKCU | 12 / 12 | 3 | 0 | 0 | 0 | 0 |
| PACK_PKDT | PACK PKDT | 12 / 12 | 5 | 0 | 0 | 0 | 0 |
| PACK_PLDT | PACK PLDT | 16 / 16 | 3 | 0 | 0 | 0 | 0 |
| PACK_PSDT | PACK PSDT | 12 / 12 | 6 | 0 | 0 | 0 | 0 |
| PERK_DATA | PERK DATA | 4 / 4 | 4 | 0 | 0 | 0 | 0 |
| PNDT_ORBITAL | PNDT ENAM | 72 / 72 | 12 | 0 | 0 | 0 | 0 |
| PNDT_ORBITED | PNDT FNAM | 24 / 24 | 4 | 0 | 0 | 0 | 0 |
| PNDT_GALAXY | PNDT GNAM | 12 / 12 | 3 | 0 | 0 | 0 | 0 |
| PNDT_ATMO | PNDT INAM | 16 / 16 | 4 | 0 | 0 | 0 | 0 |
| PROD | PROJ PROD | 81 / 81 | 21 | 0 | 0 | 0 | 0 |
| QUST_DNAM | QUST DNAM | 12 / 12 | 1 | 1 | 0 | 0 | 0 |
| ATKD | RACE ATKD | 48 / 48 | 12 | 0 | 0 | 0 | 0 |
| RACE_DAT2 | RACE DAT2 | 221 / 221 | 28 | 1 | 0 | 0 | 20 |
| REFR_DATA | REFR DATA | 24 / 24 | 6 | 0 | 0 | 0 | 0 |
| XESP | REFR XESP | 8 / 8 | 2 | 0 | 0 | 0 | 0 |
| XPRM | REFR XPRM | 32 / 32 | 8 | 0 | 0 | 0 | 0 |
| XTEL | REFR XTEL | 36 / 36 | 9 | 0 | 0 | 0 | 0 |
| SPIT | SPEL SPIT | 27 / 27 | 9 | 0 | 0 | 0 | 0 |
| STAT_DNAM | STAT DNAM | 8 / 8 | 2 | 0 | 0 | 0 | 0 |
| STDT_BNAM | STDT BNAM | 12 / 12 | 3 | 0 | 0 | 0 | 0 |
| STDT_ORBITED | STDT DATA | 20 / 20 | 0 | 0 | 0 | 3 | 0 |
| QNAM | WEAP QNAM | 36 / 36 | 12 | 0 | 0 | 0 | 0 |
| WAIM | WEAP WAIM | 35 / 35 | 14 | 0 | 0 | 0 | 0 |
| WAM2 | WEAP WAM2 | 23 / 23 | 8 | 0 | 0 | 0 | 0 |
| WCHG | WEAP WCHG | 14 / 14 | 5 | 0 | 0 | 0 | 0 |
| WDMG | WEAP WDMG | 62 / 62 | 17 | 0 | 0 | 0 | 0 |
| WFIR | WEAP WFIR | 45 / 45 | 18 | 0 | 0 | 0 | 0 |
| WFLG | WEAP WFLG | 12 / 12 | 12 | 0 | 0 | 0 | 0 |
| WGEN | WEAP WGEN | 24 / 24 | 6 | 0 | 0 | 0 | 0 |
| WMEL | WEAP WMEL | 13 / 13 | 4 | 0 | 0 | 0 | 0 |
| WRLO | WEAP WRLO | 10 / 10 | 4 | 0 | 0 | 0 | 0 |
| WTRM | WEAP WTRM | 17 / 17 | 5 | 0 | 0 | 0 | 0 |
| WTUR | WEAP WTUR | 29 / 29 | 8 | 0 | 0 | 0 | 0 |
| WVAR | WEAP WVAR | 49 / 49 | 3 | 0 | 0 | 0 | 10 |
| WVIS | WEAP WVIS | 24 / 24 | 6 | 0 | 0 | 0 | 0 |
| WRLD_DNAM | WRLD DNAM | 8 / 8 | 2 | 0 | 0 | 0 | 0 |
| WRLD_ONAM | WRLD ONAM | 16 / 16 | 4 | 0 | 0 | 0 | 0 |
| CTDA | (PluginForge reads it in its own module) | 32 / 32 | all | | | | |
| EFIT | (PluginForge reads it in its own module) | 12 / 12 | all | | | | |

Totals: 604 agree, 3 widened, 1 differ, 3 old only, 43 new only.

## Where they do not agree

### IPCT_DATA (IPCT DATA)
- widened: `flags` +20 `B`: PluginForge has `flags` `I`

### MGEF_DATA (MGEF DATA)
- differ: `skill_usage` +120 `f`: PluginForge has `word_120` `I`

### QUST_DNAM (QUST DNAM)
- widened: `priority` +4 `B`: PluginForge has `priority` `I`

### RACE_DAT2 (RACE DAT2)
- widened: `flags` +32 `Q`: PluginForge has `flags` `I`

### STDT_ORBITED (STDT DATA)
- old only: `gravity_well` +0 `d`
- old only: `mass` +8 `d`
- old only: `surface_gravity` +16 `f`

