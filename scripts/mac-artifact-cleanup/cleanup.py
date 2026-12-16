"""Local, fail-closed SailingSim cleanup. Preview by default."""
import argparse
import os
from pathlib import Path
import re
import signal
import stat
import subprocess
import time

MANIFEST = set(Path(__file__).with_name('bundle-files.txt').read_text().splitlines())
BUNDLE_DIRS = {str(p) for f in MANIFEST for p in Path(f).parents} - {'.'}
APP = re.compile(r'(?:main|pr?\d+[a-z]?)-([0-9a-f]{7,40})\.app')
WT = re.compile(r'wt-(?:nightly|p\d+[a-z0-9-]*)')
DAY = 86400
MAGIC = {'.cpp.o': b'\xcf\xfa\xed\xfe\x0c\x00\x00\x01', '.h.gch': b'CPCH'}


def command(*args):
    result = subprocess.run(args, capture_output=True, check=True, timeout=30)
    if result.stderr:
        raise RuntimeError(result.stderr.decode(errors='replace')[:300])
    return result.stdout.decode(errors='replace')


def git(root, *args):
    return command('/usr/bin/git', '--no-optional-locks', '-C', root, *args).strip()


def old(path, cutoff):
    s = path.lstat()
    return max(s.st_ctime, s.st_mtime) < cutoff


def walk(path):
    def fail(error):
        raise error
    for base, dirs, files in os.walk(path, onerror=fail):
        for name in dirs + files:
            yield Path(base) / name


def clean(root, wt, cutoff):
    if wt.is_symlink() or not wt.is_dir() or not WT.fullmatch(wt.name):
        return False
    if os.path.lexists(wt / '.keep-artifacts'):
        return False
    if not (wt / '.git').is_file() or (wt / '.git').is_symlink():
        return False
    if not old(wt, cutoff) or any(not old(p, cutoff) for p in walk(wt)):
        return False
    meta = Path(git(wt, 'rev-parse', '--absolute-git-dir'))
    if (meta.parent != root / '.git/worktrees' or meta.resolve() != meta
            or (meta / 'gitdir').read_text().strip() != str(wt / '.git')
            or (meta / 'locked').exists() or (meta / 'index.lock').exists()
            or not old(meta / 'HEAD', cutoff) or not old(meta / 'index', cutoff)):
        return False
    if git(wt, 'rev-parse', '--abbrev-ref', 'HEAD') != 'HEAD':
        return False
    return (not git(wt, 'status', '--porcelain', '-uall', '--ignore-submodules=none')
            and not git(wt, 'ls-files', '--', 'Binaries', 'Saved', 'Intermediate'))


def safe_bundle(path, cutoff):
    if path.is_symlink() or not path.is_dir() or not old(path, cutoff):
        return False
    files, dirs = set(), set()
    for p in walk(path):
        s = p.lstat()
        if not old(p, cutoff):
            return False
        name = str(p.relative_to(path))
        if stat.S_ISDIR(s.st_mode):
            dirs.add(name)
        elif stat.S_ISREG(s.st_mode) and s.st_nlink == 1:
            files.add(name)
        else:
            return False
    return files == MANIFEST and dirs == BUNDLE_DIRS


def candidates(root, now):
    art = root / 'Artifacts'
    for wt in sorted(art.glob('wt-*')):
        if not clean(root, wt, now - 14 * DAY):
            continue
        for rel in ('Binaries/Mac/SailingSim.app', 'Saved/StagedBuilds/Mac/SailingSim.app'):
            app = wt / rel
            if app.resolve() == app and safe_bundle(app, now - 14 * DAY):
                git(wt, 'check-ignore', rel)
                yield wt, app
        cache = wt / 'Intermediate/Build/Mac/arm64'
        if cache.resolve() == cache and cache.is_dir():
            git(wt, 'check-ignore', str(cache.relative_to(wt)))
            yield wt, cache
    for folder in sorted(art.glob('claude-*/apps')):
        if folder.resolve() != folder or not re.fullmatch('claude-[0-9a-f]+', folder.parent.name):
            continue
        for app in sorted(folder.glob('*.app')):
            match = APP.fullmatch(app.name)
            if not match or not safe_bundle(app, now - 30 * DAY):
                continue
            if git(root, 'ls-files', '--', str(app.relative_to(root))):
                continue
            git(root, 'check-ignore', str(app.relative_to(root)))
            if os.path.lexists(str(app) + '.keep'):
                continue
            try:
                git(root, 'rev-parse', '--verify', match[1] + '^{commit}')
            except subprocess.CalledProcessError:
                print('Skipped: no matching commit', app)
                continue
            yield app, app


def busy(scope):
    ps = command('/bin/ps', '-axww', '-o', 'command=')
    if any(re.search(r'UnrealEditor|UnrealBuildTool|UnrealPak|ShaderCompileWorker|'
                     r'AutomationTool\.dll|SailingSim\.app/|/SailingSim( |$)|'
                     r'/(?:build|gate|package-mac|nightly|bench[^/]*)\.sh\b', line)
           or scope.name in line or (scope.suffix == '.app' and scope.parent.parent.name in line)
           for line in ps.splitlines()):
        return True
    opened = command('/usr/sbin/lsof', '-nP', '-u', str(os.getuid()), '-Fn')
    if 'n/' not in opened:
        raise RuntimeError('No usable open-file inventory')
    return any(line.startswith('n' + str(scope)) for line in opened.splitlines())


def objects(cache, cutoff):
    for p in walk(cache):
        magic = next((m for suffix, m in MAGIC.items() if p.name.endswith(suffix)), None)
        if not magic or p.resolve() != p or not old(p, cutoff):
            continue
        s = p.lstat()
        if not stat.S_ISREG(s.st_mode) or s.st_nlink != 1:
            continue
        with p.open('rb') as f:
            if f.read(len(magic)) == magic:
                yield p


def process(root, scope, target, now, apply):
    standalone = scope == target
    cutoff = now - (30 if standalone else 14) * DAY
    if target.resolve() != target or busy(scope):
        print('Skip busy or redirected', target)
        return
    if not standalone and not clean(root, scope, cutoff):
        return
    bundle = target.suffix == '.app'
    if bundle:
        if not safe_bundle(target, cutoff):
            return
        command('/usr/bin/codesign', '--verify', '--strict', target)
        files = [target / name for name in sorted(MANIFEST)]
    else:
        files = list(objects(target, cutoff))
    if not files:
        return
    total = sum(p.stat().st_size for p in files)
    print('Removing' if apply else 'Would remove', len(files), 'files,',
          round(total / 2**30, 2), 'GiB in', target, flush=True)
    if not apply or busy(scope) or target.resolve() != target:
        return
    if standalone and os.path.lexists(str(target) + '.keep'):
        return
    if not standalone and not clean(root, scope, cutoff):
        return
    if bundle and not safe_bundle(target, cutoff):
        return
    # Only unlink known files. Never recursively delete a directory.
    for p in files:
        if p.resolve() != p or not old(p, cutoff):
            raise RuntimeError('Changed during cleanup: ' + str(p))
        p.unlink()
    if bundle:
        for d in sorted(BUNDLE_DIRS, key=lambda x: x.count('/'), reverse=True):
            (target / d).rmdir()
        target.rmdir()


def run(root, apply=False):
    art = root / 'Artifacts'
    if art.resolve() != art or not (root / 'SailingSim.uproject').is_file():
        raise RuntimeError('Unexpected project layout')
    if Path(git(root, 'rev-parse', '--path-format=absolute', '--git-common-dir')) != root / '.git':
        raise RuntimeError('Cleanup requires the primary checkout')
    lock = art / 'mac-build.lock'
    if os.path.lexists(lock):
        print('Skipped: build lock present')
        return
    if git(root, 'ls-files', '--', 'Artifacts'):
        raise RuntimeError('Tracked artifacts present')
    now = time.time()
    for scope, target in candidates(root, now):
        if os.path.lexists(lock):
            print('Skipped: build lock present')
            return
        if not apply:
            process(root, scope, target, now, False)
            continue
        if busy(scope):
            print('Skipped: development activity', scope)
            continue
        # Same exclusive-create protocol as mac-lock.sh. Never wait or steal.
        try:
            fd = os.open(lock, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
        except FileExistsError:
            print('Skipped: build lock acquired by another job')
            return
        try:
            os.write(fd, f'artifact-cleanup {os.getpid()} {time.ctime()}\n'.encode())
            process(root, scope, target, now, True)
        finally:
            if os.path.samestat(os.fstat(fd), lock.lstat()):
                lock.unlink()
            os.close(fd)
    print('Scan complete')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('project', type=Path)
    parser.add_argument('--apply', action='store_true')
    args = parser.parse_args()
    def stop(*_):
        raise SystemExit(1)
    signal.signal(signal.SIGTERM, stop)
    print(time.ctime(), 'scheduled cleanup' if args.apply else 'preview', flush=True)
    run(args.project.resolve(), args.apply)
