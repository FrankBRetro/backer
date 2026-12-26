import glob, os, random, shutil, subprocess, sys, tempfile, unittest

SPASM, PRG = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
NAME = os.path.basename(PRG)
WORK = tempfile.mkdtemp(prefix='gem')
EMU = os.path.join(WORK, 'emu68')


class App(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp(dir=WORK)
        os.mkdir(os.path.join(self.d, 'CLIPBRD'))
        shutil.copy(PRG, os.path.join(self.d, NAME))

    def put(self, n, s):
        p = os.path.join(self.d, n)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'wb') as f:
            f.write(s if isinstance(s, bytes) else s.replace('\n', '\r\n').encode('latin-1'))

    def get(self, n, how='latin-1'):
        with open(os.path.join(self.d, n), 'rb') as f:
            s = f.read()
        return s.decode(how).replace('\r\n', '\n') if how else s

    def there(self, n):
        return os.path.exists(os.path.join(self.d, n))

    def run_(self, script, *args, multi=True, limit=9000, **env):
        if os.environ.get('EMU_THREADS'):       # the work goes on beside the window: texts come when they come
            script = script.replace('\nexpect ', '\nuntil ')
        self.put('../s', script)
        e = dict(os.environ, EMU_LONG='1', **{k: str(v) for k, v in env.items()})
        if multi:
            e.update(EMU_MULTI='1', EMU_MINT='1')
        r = subprocess.run([EMU, '-max', str(limit), '-gem', '../s', NAME, *args], cwd=self.d, env=e, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300)
        out = r.stdout.decode('latin-1')
        for p in glob.glob(os.path.join(self.d, '*.ppm')):
            if os.environ.get('SHOTS'):
                shutil.copy(p, os.path.join(os.environ['SHOTS'], self._testMethodName + '-' + os.path.basename(p)))
            os.remove(p)
        self.assertEqual(r.returncode, 0, out)
        self.assertNotIn('left open', out)
        return out

    MODES = {}, {'EMU_MONO': 1}, {'EMU_FONT': '8x8'}, {'EMU_FONT': '10x20'}


T0 = 1_750_000_000


class Tests(App):
    def setUp(self):
        super().setUp()
        r = random.Random(4)
        self.big = bytes(r.randrange(256) for _ in range(90000))
        self.long = b''.join(b'line %d of a text that is packed well\r\n' % (i % 50) for i in range(3000))
        self.files = {'TEXTS/A.TXT': b'Hello\r\n', 'TEXTS/LONG.TXT': self.long, 'TEXTS/SUB/B.BIN': self.big, 'TEXTS/SUB/EMPTY': b'', 'TEXTS/OLD.BAK': b'x', 'SRC/M.C': b'int main;'}
        for n, b in self.files.items():
            self.put(n, b)
            self.touch(n, T0)

    def touch(self, n, t):
        os.utime(os.path.join(self.d, n), (t, t))

    def rexx(self, *pairs, **env):              # commands with their answers
        s, more = '', env.pop('before', '')
        for p in pairs:
            if isinstance(p, str) and p[:1] == '>':
                s += p[1:] + '\n'
                continue
            c, want = p if isinstance(p, tuple) else (p, None)
            rc = 0
            if c[0] == '!':
                rc, c = 10, c[1:]
            s += 'rexx %d %s\n' % (rc, c) + ('result %s\n' % want if want is not None else '')
        return self.run_(more + s + 'rexx 0 QUIT\n', EMU_REXX=1, EMU_DATES=1, limit=9000, **env)

    SET = 'NEWSET My texts', 'FOLDER "My texts" C:\\TEXTS', 'TO "My texts" C:\\BACKUP', 'SKIP "My texts" *.BAK'

    def same(self, folder, names):
        for n in names:
            self.assertEqual(self.get(folder + n, None), self.files[n], n)
            self.assertEqual(int(os.path.getmtime(os.path.join(self.d, folder + n))), T0, n)

    def test_round(self):                       # a full one, one of what has changed, and both back
        self.rexx(*self.SET, ('BACKUP "My texts"', '=4'), ('BACKUP "My texts"', '=0'), ('FILES "My texts" 1', 'C:\\TEXTS\\LONG.TXT|%d|1' % len(self.long)))
        self.assertLess(os.path.getsize(os.path.join(self.d, 'BACKUP/MYTE0001.B01')), 100000)
        self.put('TEXTS/A.TXT', b'Hello again\r\n')
        os.remove(os.path.join(self.d, 'TEXTS/LONG.TXT'))
        self.put('TEXTS/NEW.TXT', b'new')
        self.rexx(('BACKUP "My texts"', '=2'), ('FILES "My texts" 2', 'NEW.TXT|3|2'), ('CHECK "My texts"', '=6'), ('DONE "My texts"', '|C|2|'),
                  ('RESTORE "My texts" 1 * C:\\BACK', '=4'), ('RESTORE "My texts" 2 * C:\\BACK2', '=4'))
        self.same('BACK/', ['TEXTS/A.TXT', 'TEXTS/LONG.TXT', 'TEXTS/SUB/B.BIN', 'TEXTS/SUB/EMPTY'])
        self.assertFalse(self.there('BACK/TEXTS/OLD.BAK'))
        self.assertEqual(self.get('BACK2/TEXTS/A.TXT', None), b'Hello again\r\n')
        self.same('BACK2/', ['TEXTS/SUB/B.BIN'])
        self.assertFalse(self.there('BACK2/TEXTS/LONG.TXT'))

    def test_broken(self):                      # one letter is another one: only that file is lost, and Backer says so
        self.rexx(*self.SET, 'BACKUP "My texts"')
        p = os.path.join(self.d, 'BACKUP/MYTE0001.B01')
        b = bytearray(open(p, 'rb').read())
        i = b.index(self.big[1000:1010])
        b[i] ^= 1
        open(p, 'wb').write(b)
        self.rexx(('CHECK "My texts"', '=3'), ('NOTES', 'Is broken in the backup: C:\\TEXTS\\SUB\\B.BIN'), ('RESTORE "My texts" 1 * C:\\BACK', '=3'))
        self.same('BACK/', ['TEXTS/A.TXT', 'TEXTS/LONG.TXT'])
        open(p, 'wb').write(b[:50000])
        self.rexx('!CHECK "My texts"', ('ERROR', 'no end'))

    def test_old_ones(self):                    # after three full ones the first goes, with what belongs to it
        steps = list(self.SET)
        for i in range(5):
            steps += ['BACKUP "My texts" FULL']
        self.rexx(*steps, ('DONE "My texts"', '3|'))
        self.assertEqual(sorted(os.listdir(os.path.join(self.d, 'BACKUP'))), ['MYTE0003.B01', 'MYTE0004.B01', 'MYTE0005.B01'])

    def test_disks(self):                       # two disks, and the wrong one when they are read
        os.mkdir(os.path.join(self.d, 'A1'))
        os.mkdir(os.path.join(self.d, 'A2'))
        self.rexx(*self.SET[:2], 'TO "My texts" A:\\', 'SKIP "My texts" *.TXT', EMU_FLOPPY=60000)
        self.run_('key ^F\nidle 9\nexpect Put in disk 2\ndisk 2\nkey Return\nidle\nexpect 3 files\nkey ^Q\n', EMU_FLOPPY=60000, EMU_DATES=1, limit=9000)
        a, b = os.listdir(os.path.join(self.d, 'A1')), os.listdir(os.path.join(self.d, 'A2'))
        self.assertEqual((a, b), (['MYTE0001.B01'], ['MYTE0001.B02']))
        self.assertLessEqual(os.path.getsize(os.path.join(self.d, 'A1', a[0])), 60000)
        out = self.run_('key ^K\nidle 9\nexpect Put in disk 2\nkey Return\nexpect not the right one\ndisk 2\nkey Return\nidle\nexpect Put in disk 1\ndisk 1\nkey Return\nexpect Put in disk 2\ndisk 2\nkey Return\nidle\nexpect all 3 files are fine\nkey ^Q\n', EMU_FLOPPY=60000, EMU_DATES=1, limit=9000)

    def test_adopt(self):                       # the program's own notes are gone: the backups tell what they are
        self.rexx(*self.SET, 'BACKUP "My texts"')
        self.put('TEXTS/A.TXT', b'other')
        self.rexx('BACKUP "My texts"')
        os.remove(os.path.join(self.d, 'BACKER.SET'))
        self.rexx('ADOPT C:\\BACKUP\\MYTE0002.B01', ('SETS', '=My texts|20261223|7|C:\\BACKUP\\'), ('DONE "My texts"', '2|20261223'), ('RESTORE "My texts" 1 LONG C:\\BACK', '=1'), '!ADOPT C:\\SRC\\M.C')
        self.same('BACK/', ['TEXTS/LONG.TXT'])

    def test_window(self):
        self.rexx(*self.SET, 'NEWSET Sources', 'FOLDER Sources C:\\SRC', 'TO Sources C:\\BACKUP')
        for env in (*self.MODES, {'EMU_COLOURS': 256}):
            self.put('THEME.INF', 'Dune 3\r\n' if 'EMU_COLOURS' in env else 'Atari 0\r\n')
            self.run_('expect My texts\nkey ^B\nidle 400\nshot a.ppm\nkey ^E\nexpect Leave out\nshot b.ppm\nkey Undo\nkey ^R\nidle\nexpect As of\nshot c.ppm\nkey Undo\nkey ^Q\n', EMU_DATES=1, limit=9000, **env)

    def test_by_hand(self):                     # a new set in its dialog, a backup, a file back over a newer one
        self.run_('key ^N\nexpect Folders\ntype Work\nclicktext Add...\nidle\nkey Return\nexpect\n'.replace('expect\n', '') + 'key Undo\nidle\nkey ^Q\n')
        self.rexx(*self.SET, 'BACKUP "My texts"')
        self.put('TEXTS/A.TXT', b'spoilt')
        self.run_('key ^R\nidle\nclicktext A.TXT\nclicktext Bring them back\nexpect Replace the file\nkey Return\nidle 5\nexpect One file was brought back\nkey ^Q\n', EMU_DATES=1, limit=9000)
        self.same('', ['TEXTS/A.TXT'])

    def test_errors(self):
        self.rexx('!BACKUP Nobody', 'NEWSET X', '!NEWSET X', '!BACKUP X', ('ERROR', 'no folders'), 'FOLDER X C:\\SRC', '!BACKUP X', ('ERROR', 'no place'), 'TO X C:\\DEEP', ('BACKUP X', '=1'), '!RESTORE X 7 * C:\\B', '!FILES X 9')

    def test_full_disk(self):                   # a disk that is full in the middle, and no other one: nothing is left behind
        os.mkdir(os.path.join(self.d, 'A1'))
        self.rexx(*self.SET[:2], 'TO "My texts" A:\\', EMU_FLOPPY=60000)
        self.run_('key ^F\nidle 9\nexpect Put in disk 2\nclicktext No\nidle\nexpect Stopped\nkey Return\nkey ^Q\n', EMU_FLOPPY=60000, EMU_DATES=1, limit=9000)


if __name__ == '__main__':
    subprocess.run(['cc', '-O2', '-w', '-o', EMU, *glob.glob(SPASM + '/tests/emu/*.c'), '-lm'], check=True)
    names = [a if '.' in a else 'Tests.' + a for a in sys.argv[3:]]
    del sys.argv[1:]
    try:
        r = unittest.TextTestRunner(verbosity=1).run(unittest.defaultTestLoader.loadTestsFromNames(names or ['Tests'], sys.modules['__main__']))
    finally:
        shutil.rmtree(WORK, True)
    sys.exit(not r.wasSuccessful())
