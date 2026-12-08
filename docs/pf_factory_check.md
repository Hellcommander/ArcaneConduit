# The factories' single-value subrecords held against PluginForge

`python ArcaneConduit/tools/pf_factory_check.py --md <this file>`. Each row is one line of a factory in `sfform.py` that writes a subrecord as one value. named = PluginForge has a named, measured field of that kind. size = no such field, but the game's own records all have that subrecord in exactly that size on that record type. differ = PluginForge or the game's records say something else. nobody = no record of the game's files has that subrecord on that type.

321 lines: 178 named, 139 size, 0 differ, 4 nobody.

## nobody (4)

| record | subrecord | written as | factory | what PluginForge and the game's records say |
|---|---|---|---|---|
| IDLM | RNAM | formid | idlm | no record of the game has it on this type |
| LIGH | FULL | string | ligh | no record of the game has it on this type |
| STDT | HNAM | formid | star | no record of the game has it on this type |
| STDT | SNAM | formid | star | no record of the game has it on this type |

## size (139)

| record | subrecord | written as | factory | what PluginForge and the game's records say |
|---|---|---|---|---|
| ACHR | XLCN | formid | achr | 4 bytes in all 10,949 of the game's records that have it |
| ACTI | FLLD | u32 | acti | 4 bytes in all 1,951 of the game's records that have it |
| ARMA | FLLD | u32 | arma | 4 bytes in all 1,242 of the game's records that have it |
| ARMA | MOD4 | string | arma | text or a 4-byte string ID in the game's records (72, 74, 76 bytes) |
| ARMA | MOD5 | string | arma | text or a 4-byte string ID in the game's records (72, 76, 74 bytes) |
| ARMO | FLLD | u32 | armo | 4 bytes in all 1,170 of the game's records that have it |
| ARMO | INDX | u16 | armo | 2 bytes in all 1,170 of the game's records that have it |
| ARMO | STOP | marker | armo | 0 bytes in all 1,170 of the game's records that have it |
| BIOM | BIAS | formid | biom | 4 bytes in all 433 of the game's records that have it |
| BIOM | BIMT | formid | biom | 4 bytes in all 433 of the game's records that have it |
| BIOM | BMC1 | bgra | biom | 4 bytes in all 434 of the game's records that have it |
| BIOM | BMC2 | bgra | biom | 4 bytes in all 434 of the game's records that have it |
| BIOM | BMC3 | bgra | biom | 4 bytes in all 434 of the game's records that have it |
| BIOM | CNAM | rgba | biom | 4 bytes in all 434 of the game's records that have it |
| BIOM | EFSD | string | biom | text or a 4-byte string ID in the game's records (48, 51, 50 bytes) |
| BIOM | INAM | formid | biom | 4 bytes in all 329 of the game's records that have it |
| BIOM | JNAM | string | biom | text or a 4-byte string ID in the game's records (30, 35, 32 bytes) |
| BIOM | MNAM | u8 | biom | 1 bytes in all 434 of the game's records that have it |
| BIOM | NAM2 | formid | biom | 4 bytes in all 434 of the game's records that have it |
| BIOM | NAM3 | formid | biom | 4 bytes in all 434 of the game's records that have it |
| BIOM | NAM4 | formid | biom | 4 bytes in all 434 of the game's records that have it |
| BIOM | NNAM | formid | biom | 4 bytes in all 434 of the game's records that have it |
| BIOM | TNAM | u32 | biom | 4 bytes in all 434 of the game's records that have it |
| BIOM | TX16 | string | biom | text or a 4-byte string ID in the game's records (67, 74, 63 bytes) |
| BIOM | UNAM | f32 | biom | 4 bytes in all 434 of the game's records that have it |
| BIOM | WNAM | f32 | biom | 4 bytes in all 434 of the game's records that have it |
| BIOM | YNAM | f32 | biom | 4 bytes in all 434 of the game's records that have it |
| BOOK | FLLD | u32 | book | 4 bytes in all 1,370 of the game's records that have it |
| BPTD | BPNT | string | bptd | text or a 4-byte string ID in the game's records (7, 8, 9 bytes) |
| BPTD | BPTN | string | bptd | text or a 4-byte string ID in the game's records (4 bytes) |
| BPTD | DNAM | string | bptd | text or a 4-byte string ID in the game's records (1 bytes) |
| BPTD | ENAM | string | bptd | text or a 4-byte string ID in the game's records (1, 8, 63 bytes) |
| BPTD | FNAM | string | bptd | text or a 4-byte string ID in the game's records (1, 7, 8 bytes) |
| BPTD | NAM4 | string | bptd | text or a 4-byte string ID in the game's records (59, 60, 63 bytes) |
| CELL | XCGD | string | cell | text or a 4-byte string ID in the game's records (46, 54 bytes) |
| CELL | XCIB | u8 | cell | 1 bytes in all 1 of the game's records that have it |
| CELL | XEMP | string | cell | text or a 4-byte string ID in the game's records (54, 37, 41 bytes) |
| CELL | XILS | f32 | cell | 4 bytes in all 40,586 of the game's records that have it |
| CONT | COCT | u32 | cont | 4 bytes in all 677 of the game's records that have it |
| CONT | FLLD | u32 | cont | 4 bytes in all 866 of the game's records that have it |
| CONT | STOP | marker | cont | 0 bytes in all 866 of the game's records that have it |
| CSTY | FNAM | u32 | csty | 4 bytes in all 177 of the game's records that have it |
| EQUP | ANAM | formid | equp | 4 bytes in all 25 of the game's records that have it |
| FLOR | FLLD | u32 | flor | 4 bytes in all 302 of the game's records that have it |
| FLOR | PNAM | rgba | flor | 4 bytes in all 302 of the game's records that have it |
| FLOR | STOP | marker | flor | 0 bytes in all 302 of the game's records that have it |
| FURN | FLLD | u32 | furn | 4 bytes in all 1,048 of the game's records that have it |
| FURN | STOP | marker | furn | 0 bytes in all 1,048 of the game's records that have it |
| FURN | WBDT | u8 | furn | 1 bytes in all 1,048 of the game's records that have it; PluginForge reads parts of it by name (struct) |
| GBFM | STOP | marker | gbfm | 0 bytes in all 4,083 of the game's records that have it |
| GBFM | STRV | string | gbfm | text or a 4-byte string ID in the game's records (26, 23 bytes) |
| IDLM | FLLD | u32 | idlm | 4 bytes in all 18 of the game's records that have it |
| IDLM | QNAM | formid | idlm | 4 bytes in all 2 of the game's records that have it |
| IPCT | FLLD | u32 | ipct | 4 bytes in all 1,459 of the game's records that have it |
| KEYM | FLLD | u32 | keym | 4 bytes in all 345 of the game's records that have it |
| KYWD | DNAM | string | kywd | text or a 4-byte string ID in the game's records (175, 57, 36 bytes) |
| KYWD | FNAM | u32 | kywd | 4 bytes in all 6,982 of the game's records that have it |
| LIGH | FLLD | u32 | ligh | 4 bytes in all 1,723 of the game's records that have it |
| MISC | FLLD | u32 | misc | 4 bytes in all 1,499 of the game's records that have it |
| MOVT | KNAM | f32 | movt | 4 bytes in all 43 of the game's records that have it |
| MOVT | LNAM | f32 | movt | 4 bytes in all 43 of the game's records that have it |
| NPC_ | COCT | u32 | npc | 4 bytes in all 2,296 of the game's records that have it |
| NPC_ | DATA | marker | npc | 0 bytes in all 8,454 of the game's records that have it |
| NPC_ | EDCT | u8 | npc | 1 bytes in all 8,454 of the game's records that have it |
| NPC_ | NAM4 | f32 | npc | 4 bytes in all 8,454 of the game's records that have it |
| NPC_ | NAM6 | f32 | npc | 4 bytes in all 8,454 of the game's records that have it |
| NPC_ | PRON | u8 | npc | 1 bytes in all 8,454 of the game's records that have it |
| NPC_ | STON | u8 | npc | 1 bytes in all 8,454 of the game's records that have it |
| OMOD | FLLD | u32 | omod | 4 bytes in all 3,341 of the game's records that have it |
| OMOD | LNAM | formid | omod | 4 bytes in all 14 of the game's records that have it |
| PACK | CNAM | formid | pack | 4 bytes in 6,180 of the game's records; the type uses the tag in several places and sizes (1 bytes x25595, 4 bytes x6180) |
| PACK | UNAM | u8 | pack | 1 bytes in all 4,599 of the game's records that have it |
| PACK | XNAM | u8 | pack | 1 bytes in all 4,601 of the game's records that have it |
| PERK | DATA | formid | perk | 4 bytes in 727 of the game's records; the type uses the tag in several places and sizes (3 bytes x2098, 4 bytes x727, 6 bytes x45) |
| PERK | PRKF | marker | perk | 0 bytes in all 509 of the game's records that have it |
| PERK | PRRF | marker | perk | 0 bytes in all 609 of the game's records that have it |
| PERK | PRRK | marker | perk | 0 bytes in all 609 of the game's records that have it; PluginForge reads parts of it by name (perk_ranks) |
| PERK | PRUC | u32 | perk | 4 bytes in all 609 of the game's records that have it |
| PKIN | VNAM | u32 | pkin | 4 bytes in all 15,484 of the game's records that have it |
| PNDT | BDED | marker | planet | 0 bytes in all 1,786 of the game's records that have it |
| PNDT | BDST | marker | planet | 0 bytes in all 1,786 of the game's records that have it |
| PNDT | GNAM | f32 | planet | 4 bytes in 1,786 of the game's records; the type uses the tag in several places and sizes (4 bytes x1786, 12 bytes x1786) |
| PNDT | NNAM | u32 | planet | 4 bytes in all 952 of the game's records that have it |
| RACE | ANAM | string | race | text or a 4-byte string ID in the game's records (42, 49, 43 bytes) |
| RACE | ATKE | string | race | text or a 4-byte string ID in the game's records (19, 14, 24 bytes) |
| RACE | ATKT | string | race | text or a 4-byte string ID in the game's records (11 bytes) |
| RACE | ATKW | formid | race | 4 bytes in all 21 of the game's records that have it |
| RACE | DNAM | string | race | text or a 4-byte string ID in the game's records (31, 25, 28 bytes) |
| RACE | FLLD | u32 | race | 4 bytes in all 50 of the game's records that have it |
| RACE | FNAM | marker | race | 0 bytes in all 50 of the game's records that have it |
| RACE | INDX | u32 | race | 4 bytes in all 50 of the game's records that have it |
| RACE | MNAM | marker | race | 0 bytes in all 50 of the game's records that have it |
| RACE | NAM1 | marker | race | 0 bytes in all 50 of the game's records that have it |
| RACE | NAM5 | string | race | text or a 4-byte string ID in the game's records (49, 42, 43 bytes) |
| RACE | NAM6 | string | race | text or a 4-byte string ID in the game's records (42, 45, 43 bytes) |
| REFR | FNAM | u32 | refr | 4 bytes in all 786 of the game's records that have it |
| REFR | INAM | formid | refr | 4 bytes in 6,762 of the game's records; the type uses the tag in several places and sizes (2 bytes x1767709, 4 bytes x6762) |
| REFR | TNAM | u16 | refr | 2 bytes in all 786 of the game's records that have it |
| REFR | UNAM | u32 | refr | 4 bytes in all 786 of the game's records that have it |
| REFR | VISI | u8 | refr | 1 bytes in all 786 of the game's records that have it |
| REFR | VNAM | u16 | refr | 2 bytes in all 786 of the game's records that have it |
| REFR | XLCN | formid | refr | 4 bytes in all 138 of the game's records that have it |
| REFR | XMRK | marker | refr | 0 bytes in all 786 of the game's records that have it |
| REFR | XPPA | marker | refr | 0 bytes in all 6,762 of the game's records that have it |
| REFR | XPRD | f32 | refr | 4 bytes in all 6,762 of the game's records that have it |
| REFR | XRDS | f32 | refr | 4 bytes in all 251,898 of the game's records that have it |
| SFBK | GNAM | u8 | overlay_block | 1 bytes in all 1,877 of the game's records that have it |
| SFBK | HNAM | u16 | overlay_block | 2 bytes in all 1,877 of the game's records that have it |
| SFBK | INAM | u8 | overlay_block | 1 bytes in all 1,877 of the game's records that have it |
| SFBK | JNAM | u8 | overlay_block | 1 bytes in all 1,877 of the game's records that have it |
| SFBK | KNAM | u8 | overlay_block | 1 bytes in all 1,877 of the game's records that have it |
| SFTR | CNAM | u32 | surface_tree | 4 bytes in all 1,514 of the game's records that have it |
| SFTR | DNAM | u32 | surface_tree | 4 bytes in all 1,514 of the game's records that have it |
| STAT | FLLD | u32 | stat | 4 bytes in all 22,309 of the game's records that have it |
| STDT | BNAM | vec3 | star | 12 bytes in all 123 of the game's records that have it; PluginForge reads parts of it by name (floats) |
| WEAP | OBTE | u32 | weap | 4 bytes in all 137 of the game's records that have it; PluginForge reads parts of it by name (object_templates) |
| WEAP | OBTF | marker | weap | 0 bytes in all 137 of the game's records that have it |
| WRLD | BNAM | formid | wrld | 4 bytes in all 97 of the game's records that have it |
| WRLD | DATA | u8 | landing_wrld | 1 bytes in all 569 of the game's records that have it |
| WRLD | DATA | u8 | wrld | 1 bytes in all 569 of the game's records that have it |
| WRLD | FNAM | u8 | landing_wrld | 1 bytes in all 569 of the game's records that have it |
| WRLD | FNAM | u8 | wrld | 1 bytes in all 569 of the game's records that have it |
| WRLD | GNAM | f32 | landing_wrld | 4 bytes in all 569 of the game's records that have it |
| WRLD | GNAM | f32 | wrld | 4 bytes in all 569 of the game's records that have it |
| WRLD | HNAM | u8 | landing_wrld | 1 bytes in all 569 of the game's records that have it |
| WRLD | HNAM | u8 | wrld | 1 bytes in all 569 of the game's records that have it |
| WRLD | NAM2 | formid | landing_wrld | 4 bytes in all 209 of the game's records that have it |
| WRLD | NAM2 | formid | wrld | 4 bytes in all 209 of the game's records that have it |
| WRLD | NAM3 | formid | landing_wrld | 4 bytes in all 569 of the game's records that have it |
| WRLD | NAM3 | formid | wrld | 4 bytes in all 569 of the game's records that have it |
| WRLD | NAM4 | f32 | landing_wrld | 4 bytes in all 569 of the game's records that have it |
| WRLD | NAM4 | f32 | wrld | 4 bytes in all 569 of the game's records that have it |
| WRLD | NAM7 | string | landing_wrld | text or a 4-byte string ID in the game's records (30, 32, 35 bytes) |
| WRLD | NAMA | f32 | landing_wrld | 4 bytes in all 569 of the game's records that have it |
| WRLD | NAMA | f32 | wrld | 4 bytes in all 569 of the game's records that have it |
| WRLD | PNAM | u16 | wrld | 2 bytes in all 8 of the game's records that have it |
| WRLD | WNAM | formid | wrld | 4 bytes in all 8 of the game's records that have it |
| WRLD | ZNAM | formid | landing_wrld | 4 bytes in all 30 of the game's records that have it |
| WRLD | ZNAM | formid | wrld | 4 bytes in all 30 of the game's records that have it |

