# Does a system reset stop a software-started IWDG1? Core held at the reset vector, IWDG not frozen.
proc rd {a} { return [lindex [read_memory $a 32 1] 0] }
init
halt
set optsr [rd 0x5200201C]
echo [format "OPTSR_CUR 0x%08x IWDG1_SW=%d SWAP_BANK=%d" $optsr [expr {($optsr>>4)&1}] [expr {($optsr>>31)&1}]]
if {(($optsr>>4)&1) != 1 || (($optsr>>31)&1) != 0} { echo "guard: refuse"; resume; shutdown }
mmw 0x580244D0 0x00010000 0
mmw 0x580244D0 0 0x00010000
echo [format "RSR cleared 0x%08x" [rd 0x580244D0]]
# start IWDG1 at /256, reload 0xFFF: about 32 s
mww 0x58004800 0xCCCC
mww 0x58004800 0x5555
mww 0x58004804 6
mww 0x58004808 0xFFF
sleep 200
echo [format "IWDG SR 0x%08x" [rd 0x5800480C]]
mww 0x58004800 0xAAAA
mmw 0x5C001054 0 0x000C0000
echo [format "APB4FZ1 0x%08x (bit 18 clear = IWDG1 counts while halted)" [rd 0x5C001054]]
# TEST: system reset, core halts at the reset vector
mmw 0xE000EDFC 0x1 0
catch {mww 0xE000ED0C 0x05FA0004}
sleep 300
catch {halt}
catch {wait_halt 3000}
echo [format "after reset: RSR 0x%08x APB4FZ1 0x%08x" [rd 0x580244D0] [rd 0x5C001054]]
mmw 0x5C001054 0 0x000C0000
mmw 0x580244D0 0x00010000 0
mmw 0x580244D0 0 0x00010000
echo "waiting 45 s halted"
sleep 45000
catch {halt}
set r [rd 0x580244D0]
echo [format "TEST RSR 0x%08x IWDG1RSTF=%d SFTRSTF=%d -> %s" $r [expr {($r>>26)&1}] [expr {($r>>24)&1}] [expr {(($r>>26)&1) ? "IWDG SURVIVED the system reset" : "IWDG stopped by the system reset"}]]
# CONTROL: start IWDG again, no reset, halted 45 s: must reset
mmw 0x580244D0 0x00010000 0
mmw 0x580244D0 0 0x00010000
mww 0x58004800 0xCCCC
mww 0x58004800 0x5555
mww 0x58004804 6
mww 0x58004808 0xFFF
sleep 200
mww 0x58004800 0xAAAA
mmw 0x5C001054 0 0x000C0000
echo "control: waiting 45 s halted"
sleep 45000
catch {halt}
set r [rd 0x580244D0]
echo [format "CONTROL RSR 0x%08x IWDG1RSTF=%d (want 1: the method sees a running IWDG)" $r [expr {($r>>26)&1}]]
# clean up: no halt on reset, freeze back, run
mmw 0xE000EDFC 0 0x1
mmw 0x5C001054 0x000C0000 0
echo [format "cleanup: DEMCR 0x%08x APB4FZ1 0x%08x" [rd 0xE000EDFC] [rd 0x5C001054]]
resume
shutdown
