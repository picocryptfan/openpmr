import os, sys
a = sys.argv[1:]
if a[0] == 'status': print('free'); sys.exit(0)
os.execvp(a[2], a[2:])
