# settings-fork: the stock's lights, fan, sleep and key beep as settings

Brief `docs/briefs/settings-fork.md`. No device, no `openocd`, no flashing. Running record: kept current with each commit.

## Commits

- Here (`settings-fork`): see Items.
- Fork (`settings-fork`): see Items.

## Items

1. `firmware/lights` (host-tested, `test_lights`): the 6-level table (16, 12, 8, 4, 2, 1 of 16 on, spread through the 16 steps as UHSDR's own dimming table spreads them), `lights_on(level, step)`, the fan rule with 1 degC hysteresis, FAN-AUTO levels (t-30)/10 capped at 3, row 3 - level, unknown temperature runs it full; a board table keyed by model id and variant (the PMR-171's row takes every model for now). `test_eepromcal` checks the import table takes none of the stock ids 34, 39, 44, 68, 69.

## Next

Fork: config ids from 495, the PMR-171 menu group, the lights glue, AUTO-SLEEP and KEY-VOLUME.
