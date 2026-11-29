# serial-glue: CAT on the RS-232 port, each reply on its frame's own port

Brief: `docs/briefs/serial-glue.md`. Running record; no device, no flashing.

## Commits
- Here (`serial-glue`): per-interface parsers and 0x0B d11 as the VFO (items 1, 6): see the log.

## Items
1. `firmware/cat`: `struct cat_ctx` holds `parser[CAT_IF_COUNT]`; `cat_rx()` feeds the iface's own parser and drops an iface out of range. Test `t_two_ports` (frames interleaved byte by byte on USB and RS-232; a frame split across bursts on USB while RS-232 talks; junk on one port; an out-of-range iface). With the single parser the interleaved case gets no reply (by construction, not run on the old code).
6. `cat_status`: `on_channel` is now `vfo_b` (d11: 0 VFO A, 1 VFO B); the fork's glue fills it from `is_vfo_b()`, catsim from its VFO. `t_status_codec` checks d11 both ways. `tools/catsim/hamlib.sh` rows vfo-B/vfo-A now expect Hamlib to read VFO B after `V VFOB` and to send `V VFOA` (the old "known" row is gone): `make -C firmware hamlib` 33/33.

## Next
Fork: per-port glue (ctx.parser[CAT_IF_USB]), UART7 driver, setting, tables, pin check, doc, builds.
