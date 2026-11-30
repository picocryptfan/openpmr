# settings-link: the menu, settings and keys from the link, on the radio, and CAT 0x54's region

Branch `settings-link` here (from cb0a30e) and in the fork (from 453eb17f). Running record.

## Items
1. Menu walk, host part: `firmware/menuwalk/` (ids, menu order, wire kinds, the change rules, SET_VALUE's step rule, the push hash). Test `test_menuwalk` (new).

## Next
- Fork glue: `drivers/pmr171/pmr171_menu_glue.c` (walk over `groups[]`, the value probe in the menu's step helpers, MENU_READ, SET_GET, SET_STEP, SET_VALUE, pushes), keys, 0x54, the filter model default.
