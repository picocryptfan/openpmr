# keys-screen report

Branch `keys-screen` (main and fork), from master 6ca2555 and fork 8fcf2ee2. 3 Dec 2026.

1. **Fork glue** (in progress): `firmware/keyslot/keymsg.c` answers KEY_LIST, KEY_SET, KEY_CLEAR over keyslot (every answer a KEY_LIST, never a master); the fork's `pmr171_crypt_glue.c` gives keyslot over `Pmr171Flash_Key*`; `pmr171_oproto_glue.c` calls it (KEY_SET and KEY_CLEAR refused with ERROR 7 in TX: no flash write while sending), cap bit 19 on both images. `test_keymsg` 18 checks, 0 failed.

## Next
- Item 1's ARM build and layout check, then item 2 (mockup view first).
