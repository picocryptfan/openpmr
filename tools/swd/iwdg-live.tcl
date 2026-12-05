# Does a stalled radio restart itself? Halts the core with the IWDG unfrozen for 40 s, then runs it.
# The verdict comes after: `run.py diag <ELF>` shows IWDG1RSTF in RCC_RSR at main if the IWDG reset it
# (the image clears RCC_RSR at main, so the read here after 40 s is 0 either way).
proc rd {a} { return [lindex [read_memory $a 32 1] 0] }
init
echo [format "running: IWDG PR %d RLR 0x%03x (want 6 and 0xfff: started at about 32 s)" [rd 0x58004804] [rd 0x58004808]]
halt
mmw 0x580244D0 0x00010000 0
mmw 0x580244D0 0 0x00010000
mmw 0x5C001054 0 0x000C0000
echo "stalled (core halted, IWDG not frozen): waiting 40 s"
sleep 40000
echo "40 s done: now run tools/swd/run.py diag <ELF> and look for IWDG1RSTF at main"
mmw 0x5C001054 0x000C0000 0
catch {resume}
shutdown
