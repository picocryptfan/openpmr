# tx-move-fix: no filter relay switched under power, every PTT source ended by the backstop and the take-back

Job of 30 Nov 2026 (brief `docs/briefs/tx-move-fix.md`), branch `tx-move-fix` here and in the fork.

## Done
- Here: `rfp_would_change` (rfpath), `rtsrule_idle` (5 s), take-back starts the 10 s refusal window (opctl), with tests.

## Next
Fork: the relay rule in `RadioManagement_ChangeFrequency`, `CatDriver_DropPtt`, the idle close in the glue; the web app's PING keep-alive; docs; builds.
