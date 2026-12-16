import tempfile
import unittest
from unittest.mock import patch
import cleanup as c


class CleanupTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = c.Path(tmp.name).resolve()
        art = self.root / 'Artifacts'
        art.mkdir()
        self.lock = art / 'mac-build.lock'
        self.wt = art / 'wt-p123'
        (self.root / 'SailingSim.uproject').touch()
        (self.root / '.gitignore').write_text('/Artifacts/\n/Intermediate/\n/Binaries/\n')
        c.git(self.root, 'init', '-q')
        c.git(self.root, 'add', '.')
        c.git(self.root, '-c', 'user.name=Test', '-c', 'user.email=test@example.com',
              'commit', '-qm', 'fixture')
        c.git(self.root, 'worktree', 'add', '-q', '--detach', str(self.wt))
        self.cache = self.wt / 'Intermediate/Build/Mac/arm64'
        self.cache.mkdir(parents=True)
        self.obj = self.cache / 'Module.cpp.o'
        self.obj.write_bytes(c.MAGIC['.cpp.o'])
        self.source = self.wt / 'SailingSim.uproject'
        self.future = c.time.time() + 40*c.DAY
        self.busy = self.enter(patch.object(c, 'busy', return_value=False))

    def enter(self, mock):
        self.addCleanup(mock.stop)
        return mock.start()

    def apply(self, apply=True):
        with patch.object(c.time, 'time', return_value=self.future):
            c.run(self.root, apply)
        self.assertFalse(self.lock.exists())

    def test_preview_recent_and_apply(self):
        other = self.cache / 'notes.cpp.o'
        other.write_text('uncommitted work')
        c.run(self.root, True)
        self.apply(False)
        self.assertTrue(self.obj.exists())
        self.apply()
        self.assertFalse(self.obj.exists())
        self.assertTrue(other.exists())
        self.assertTrue(self.source.exists())

    def test_dirty(self):
        self.source.write_text('work')
        self.apply()
        c.git(self.wt, 'add', '.')
        self.apply()
        self.assertTrue(self.obj.exists())
        self.assertEqual(self.source.read_text(), 'work')

    def test_untracked(self):
        (self.wt / 'notes').touch()
        self.apply()
        self.assertTrue(self.obj.exists())

    def test_linked_checkout_rejected(self):
        with self.assertRaisesRegex(RuntimeError, 'primary checkout'):
            c.run(self.wt, True)

    def test_pin(self):
        (self.wt / '.keep-artifacts').touch()
        self.apply()
        self.assertTrue(self.obj.exists())

    def test_locked(self):
        self.lock.write_text('another job')
        c.run(self.root, True)
        self.assertEqual(self.lock.read_text(), 'another job')
        self.assertTrue(self.obj.exists())

    def test_race(self):
        self.busy.side_effect = [False, False, True]
        self.apply()
        self.assertTrue(self.obj.exists())

    def test_open_file(self):
        with patch.object(c, 'command', side_effect=['idle', 'n'+str(self.obj)]):
            self.assertTrue(busy(self.wt))

    def test_symlink(self):
        alias = self.cache / 'alias.cpp.o'
        alias.symlink_to(self.source)
        self.apply()
        self.assertTrue(alias.is_symlink())
        self.assertTrue(self.source.exists())

    def test_protected_bundle(self):
        app = self.wt / 'Binaries/Mac/SailingSim.app'
        for name in c.MANIFEST:
            p = app / name
            p.parent.mkdir(exist_ok=True, parents=True)
            p.touch()
        note = app / 'notes'
        note.touch()
        self.apply()
        self.assertTrue(note.exists())
        note.unlink()
        with patch.object(c, 'command', side_effect=lambda *a: '' if a[0]=='/usr/bin/codesign' else command(*a)):
            self.apply()
        self.assertFalse(app.exists())


command = c.command
busy = c.busy
if __name__ == '__main__':
    unittest.main()
