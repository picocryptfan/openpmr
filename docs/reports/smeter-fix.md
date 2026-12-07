# smeter-fix: the old S-meter over other screens, and the reading high (7 Dec 2026)

Main branch `smeter-fix`, fork branch `smeter-fix` (base fork eae70011, main 9803d236). In progress.

- Test: panelsim scene `setclip` (SET > Receive, then the ADC clips 10 times and stops).
- Next: run the scene before the fix, then guard the old meter draws.
