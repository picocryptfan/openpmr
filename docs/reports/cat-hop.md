# cat-hop: stock CAT 0x49 (frequency hopping) on ours, and CAT 0x44's reply checked

Brief `docs/briefs/cat-hop.md`, 10 Dec 2026 UTC. Branch `cat-hop` in both repositories. No device.

## 0x49 (in progress)
- Dispatcher case and `hop_set` op: d0 nonzero on, zero off; d1-d4 ignored (ours has no hop count, below). On refused in TX; off works keyed.

## 0x44 (in progress)

Next: stock 0x44 case read (`stock-ana.sh func 0x0804e0d4`), the fork's `hop_set` glue, mutants, builds.
