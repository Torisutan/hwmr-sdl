#!/usr/bin/env python3
"""Plays the scenarios with a build of the game and compares every frame with the results in expected.txt.

    tests/run.py --data FOLDER [--update] [--only NAME] [--jobs N] -- COMMAND...

FOLDER is the installed game (the one with DATA in it). COMMAND starts the build, for example build/hwmr,
"qemu-aarch64-static build-arm64/hwmr" or "wine build-win/hwmr.exe". The original's files are needed, so this can not run on a public server.

A result is the MD5 of the lines "frame, random number, state of the cars, picture", so all builds have to agree in every pixel."""
import argparse, concurrent.futures, hashlib, os, pathlib, subprocess, sys, tempfile, time

HERE = pathlib.Path(__file__).resolve().parent


def play(name, command, data):
    with tempfile.TemporaryDirectory(prefix='hwmr-') as user:
        settings = HERE / 'scenarios' / (name + '.dat')
        if settings.exists():
            folder = pathlib.Path(user, 'data', 'menu')
            folder.mkdir(parents=True)
            (folder / 'settings.dat').write_bytes(settings.read_bytes())
        result = pathlib.Path(user, 'result')
        more = HERE / 'scenarios' / (name + '.args')
        start = time.time()
        try:
            run = subprocess.run(command + ['--headless', '--network=0', f'--data={data}', f'--user={user}', f'--script={HERE / "scenarios" / (name + ".txt")}',
                                            f'--hash={result}'] + (more.read_text().split() if more.exists() else []), capture_output=True, timeout=600)
        except subprocess.TimeoutExpired:
            return name, None, 'took more than 10 minutes', 600
        text = result.read_bytes().replace(b'\r', b'') if result.exists() else b''
        error = '' if run.returncode == 0 and text else f'exit code {run.returncode}: ' + run.stderr.decode(errors='replace')[-300:]
        return name, hashlib.md5(text).hexdigest(), error, time.time() - start


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--data', required=True)
    parser.add_argument('--only', action='append')
    parser.add_argument('--update', action='store_true', help='write the results to expected.txt')
    parser.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 2) // 2))
    parser.add_argument('command', nargs='+')
    args = parser.parse_args()
    file = HERE / 'expected.txt'
    expected = dict(line.split() for line in file.read_text().splitlines()) if file.exists() else {}
    names = args.only or sorted(p.stem for p in (HERE / 'scenarios').glob('*.txt'))
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for name, digest, error, seconds in pool.map(lambda n: play(n, args.command, os.path.abspath(args.data)), names):
            if args.update and not error:
                expected[name] = digest
            ok = not error and expected.get(name) == digest
            failed += not ok
            print(f'{"ok  " if ok else "FAIL"} {name} ({seconds:.1f} s) {error}')
    if args.update:
        file.write_text(''.join(f'{n} {d}\n' for n, d in sorted(expected.items())))
    sys.exit(1 if failed else 0)


main()
