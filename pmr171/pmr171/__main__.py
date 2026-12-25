import hashlib, os, sys
a = sys.argv; f = os.environ.get('FAKE', ''); d = os.environ['NR2_DIR']; st = os.environ.get('FSTATE')
if 'status' in a:
    s = open(st).read().strip()
    if s in ('dead', 'off', 'fault', 'wdg', 'wdgfor', 'nohello', 'twice'): print('no radio on the port'); sys.exit(1)
    print('firmware : %s, serial update yes\nstate    : %s, next 0x0 of 0x0\nsha256   : %s (the first bytes)' % {
        'new': ('1.0-beta1-test.14', 'idle', 'x'), 'writer': ('OpenPMR updater', 'receiving', 'x'),
        'back': ('1.0-beta1-test.15', 'idle', '7dc0a2d95e4429b9adf7b45cbd9563ae6474d4e89e8dc17871c86f671db0b840')}[s]); sys.exit(0)
i = a.index('update'); b = open(a[i + 1], 'rb').read(); r = a[a.index('--release') + 1]
if f == 'update': print('the link was lost at 41%'); sys.exit(1)
open(d + '/flash', 'w').write('new' if len(b) > 0x120000 else 'old')
print('updated: the radio runs %s, sha256 %s read back from the radio' % (r, hashlib.sha256(b).hexdigest()))
