import os, sys, importlib.util
if __name__ != '__main__' or '--dry-run' in sys.argv:
    s = importlib.util.spec_from_file_location('r', '/home/user/Work/pmr171-wt/batch-12b/tools/swd/run.py'); m = importlib.util.module_from_spec(s); s.loader.exec_module(m)
    elf_image, image_store = m.elf_image, m.image_store
    if __name__ == '__main__': sys.exit(m.main())
else:
    st = os.environ['FSTATE']; s = open(st).read().strip(); row = sys.argv[1]; end = lambda c, t: (print(t), sys.exit(c))
    open(os.environ['FSTATE'] + '.calls', 'a').write(row + '\n')
    if s == 'off': end(2, 'refused: target voltage 0.02 V outside 1.7-3.6 V: radio off')
    if row == 'heartbeat': end(0 if s in ('new', 'back') else 3, {'fault': 'heartbeat: magic ok, stage 0x15\nfault: HardFault pc 0x08143900', 'new': 'verdict: running'}.get(s, 'verdict: not running as expected'))
    if row == 'core-state': end(0, 'halted: pc 0x%s lr 0' % ('00001234' if s == 'writer' else '08143900'))
    if row == 'reset-run':
        if s == 'wdg': open(st, 'w').write('fault')
        end(0, 'reset-run: sent')
    if row == 'flash-boot-test':
        if s in ('wdg', 'wdgfor'): end(3, 'flash-boot-test: RCC_RSR shows a watchdog reset (IWDG1RSTF) since power-on: nothing written; power the radio off and on')
        if s == 'twice': open(st, 'w').write('fault'); end(3, 'flash-boot-test: openocd failed: timed out; no write confirmed; an erase of sectors 1-9 may have begun')
        if s != 'nohello': open(st, 'w').write('back')
        end(0, '0x08020000 +0xe0000 (sectors 1-7): read back ok')
    end(0, 'ok')
