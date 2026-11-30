# settings-fixes: the settings-review's six fixes

Branch `settings-fixes` here and in the fork. Running record; Next at the end.

## 1. Take-back, both ways
- `firmware/keys`: `keys_step_src` takes the panel's and the link's keys apart. While the panel's LEFT is down, and after it until the link lets go of all its keys, the link's keys are left out of the scan; each key's latest press is marked the panel's when the panel's key was down in it, and the mark lasts past the release. The glue's `Pmr171Oproto_Key` asks the mark (`Pmr171Keys_FromPanel`), not `lk_code` at the event's end.
- Tests (`test_keys` `test_source`, new API): link short LEFT stays the link's; panel short LEFT; link holding MODE and re-sending while the panel's LEFT is pressed; link holding LEFT itself.

## Next
- Items 2-6.
