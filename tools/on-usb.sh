# Sourced by tools/merge-check.sh and tools/job-checks.sh: on_usb prints what of a probe or the radio is on USB
# (" an ST-Link (0483:3748), the radio (5680:5740)"), nothing when there is none. Neither runs tests beside one until
# every branch has tools/testguard.py: on 23 Dec 2026 a test wrote a real radio's flash.
# MERGE_CHECK_USB: tools/test-merge-check.sh's folder in place of the system's.
on_usb() {
  local d v p s=
  for d in "${MERGE_CHECK_USB:-/sys/bus/usb/devices}"/*/; do
    { read -r v <"$d/idVendor" && read -r p <"$d/idProduct"; } 2>/dev/null || continue
    case $v:$p in
      0483:37*) s="$s an ST-Link ($v:$p)," ;;
      1366:*) s="$s a J-Link ($v:$p)," ;;
      5680:5740) s="$s the radio ($v:$p)," ;;
    esac
  done
  printf '%s' "${s%,}"
}
