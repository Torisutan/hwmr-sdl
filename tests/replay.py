#!/usr/bin/env python3
"""Drives the races of the scenarios, saves their replays on the options page, plays the files and compares the cars in every step.

    tests/replay.py --data FOLDER [--only NAME] [--jobs N] [--play OPTION]... -- COMMAND...

FOLDER and COMMAND are as for run.py. --play gives an option to the build that plays the file, for example --play=--aspect=16:9."""
import argparse, concurrent.futures, os, pathlib, re, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROWS_UP = 6             # from the first row of the options page to "Replays ..."


def run(command, data, user, script, result, *options):
    done = subprocess.run(command + ['--headless', '--network=0', f'--data={data}', f'--user={user}', f'--script={script}', f'--hash={result}', *options],
                          capture_output=True, timeout=300)
    if done.returncode:
        raise RuntimeError(f'exit code {done.returncode}: ' + done.stderr.decode(errors='replace')[-300:])
    return [line.split()[1:3] for line in result.read_text().splitlines()]


def race(lines):
    """The steps of the race: there are no cars in the menu."""
    return [line for line in lines if line[1] != '00000000']


def test(name, command, data, options):
    with tempfile.TemporaryDirectory(prefix='hwmr-') as folder:
        folder = pathlib.Path(folder)
        user = folder / 'user'
        settings = HERE / 'scenarios' / (name + '.dat')
        for u in (user, folder / 'other'):
            (u / 'data' / 'menu').mkdir(parents=True)
        if settings.exists():
            (user / 'data' / 'menu' / 'settings.dat').write_bytes(settings.read_bytes())
        lines = (HERE / 'scenarios' / (name + '.txt')).read_text().splitlines()
        end = next(int(line.split()[0]) for line in lines if line.endswith(' quit'))
        keep = [line for line in lines if line[:1].isdigit() and line.split()[1] in ('down', 'up', 'tap', 'move', 'button', 'mouse')]
        at = end + 300
        keep += [f'{end} up {key}' for key in sorted({line.split()[2] for line in keep if line.split()[1] == 'down'})]
        keep += [f'{end} tap ESCAPE', f'{at} tap F1']
        for i in range(ROWS_UP):
            keep.append(f'{at + 10 + i * 6} tap UP_ARROW')
        at += 10 + ROWS_UP * 6
        keep += [f'{at + 10} tap RETURN', f'{at + 20} tap S', f'{at + 40} quit']
        (folder / 'drive.txt').write_text('\n'.join(keep) + '\n')
        try:
            more = HERE / 'scenarios' / (name + '.args')
            driven = race(run(command, data, user, folder / 'drive.txt', folder / 'driven', *(more.read_text().split() if more.exists() else [])))
            files = list((user / 'replays').glob('*.replay')) if (user / 'replays').exists() else []
            if len(files) != 1:
                return name, f'{len(files)} replays were saved'
            (folder / 'watch.txt').write_text(f'{end + 600} quit\n')
            shown = race(run(command, data, folder / 'other', folder / 'watch.txt', folder / 'shown', f'--replay={files[0]}', *options))
        except (RuntimeError, subprocess.TimeoutExpired) as error:
            return name, str(error)
        size = files[0].stat().st_size
        steps = int.from_bytes(files[0].read_bytes()[(17 + 42) * 4:][:4], 'little')
        for i in range(steps):
            if i >= len(driven) or i >= len(shown) or driven[i] != shown[i]:
                return name, f'step {i} of {steps} is another one'
        return name, '', f'{steps} steps, {size} bytes'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--data', required=True)
    parser.add_argument('--only', action='append')
    parser.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 2) // 2))
    parser.add_argument('--play', action='append', default=[])
    parser.add_argument('command', nargs='+')
    args = parser.parse_args()
    names = args.only or sorted(p.stem for p in (HERE / 'scenarios').glob('*.txt') if p.stem != 'menu')
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for name, error, *more in pool.map(lambda n: test(n, args.command, os.path.abspath(args.data), args.play), names):
            failed += bool(error)
            print(f'FAIL {name}: {error}' if error else f'ok   {name} ({more[0]})')
    sys.exit(1 if failed else 0)


main()
