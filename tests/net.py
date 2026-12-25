#!/usr/bin/env python3
"""Lets copies of the game race each other over the network of this computer and compares the cars in every step.

    tests/net.py --data FOLDER [--only NAME] [--port N] -- COMMAND...

FOLDER and COMMAND are as for run.py. Every copy gets other keys, another start of the random numbers and other settings of the picture."""
import argparse, concurrent.futures, pathlib, random, subprocess, sys, tempfile

KEYS = ['LEFT_ARROW', 'RIGHT_ARROW', 'DOWN_ARROW', 'RIGHT_SHIFT', 'RIGHT_CONTROL']
# name: players, options of all, frame in which the last player leaves with Esc (0 = stays), frame in which its program ends (0 = stays)
TESTS = {
    'two': (2, [], 0, 0),
    'three': (3, ['--fixes=1'], 0, 0),
    'four': (4, [], 0, 0),
    'leave': (3, [], 2600, 0),
    'quit': (3, [], 0, 2600),
}
END = 5000


def script(path, seed, leave, end):
    r = random.Random(seed)
    lines = [(1, 'down UP_ARROW')]
    for key in KEYS:
        at = 1500
        while at < end - 100:
            at += r.randrange(20, 200)
            lines += [(at, 'down ' + key), (at + r.randrange(3, 30), 'up ' + key)]
            at += 30
    if leave:
        lines.append((leave, 'tap ESCAPE'))
    lines = sorted(lines, key=lambda line: line[0]) + [(end, 'quit')]
    path.write_text(''.join(f'{at} {what}\n' for at, what in lines))


def steps(path):
    """The steps of the race. A frame in which the game waited for the others has the same numbers as the one before."""
    result = []
    for line in path.read_text().splitlines():
        now = line.split()[1:3]
        if now[1] != '00000000' and (not result or result[-1] != now):
            result.append(now)
    return result


def test(name, command, data, port):
    count, more, leave, end = TESTS[name]
    with tempfile.TemporaryDirectory(prefix='hwmr-') as folder:
        folder = pathlib.Path(folder)
        runs = []
        for i in range(count):
            last = i == count - 1
            script(folder / f'{i}.txt', f'{name} {i}', leave if last else 0, end if last and end else END)
            picture = [[], ['--size=640x480', '--aspect=16:9'], ['--view-distance=full'], ['--opponents=0']][i]
            runs.append(subprocess.Popen(command + ['--headless', f'--data={data}', f'--user={folder / str(i)}', f'--script={folder / f"{i}.txt"}',
                                                    f'--hash={folder / f"{i}.hash"}', f'--seed={i + 7}', f'--port={port}', *more, *picture,
                                                    f'--host={count}' if i == 0 else f'--join=127.0.0.1:{port}'], stderr=subprocess.PIPE))
        errors = []
        for i, run in enumerate(runs):
            try:
                text = run.communicate(timeout=200)[1].decode(errors='replace')
            except subprocess.TimeoutExpired:
                run.kill()
                text = 'took too long'
                run.communicate()
            if run.returncode or 'runtime error' in text or 'AddressSanitizer' in text:
                errors.append(f'player {i + 1}: exit code {run.returncode} {text[-1500:]}')
        if errors:
            return name, False, '; '.join(errors)
        all_steps = [steps(folder / f'{i}.hash') for i in range(count)]
        if leave or end:
            least = [len(s) for s in all_steps[:-1]] + [300]    # the last one is compared until it left
        else:
            least = [len(s) for s in all_steps]
        length = min(least[:-1] if leave or end else least)
        if length < 1000:
            return name, False, f'only {length} steps'
        for i in range(1, count):
            for j in range(min(length, len(all_steps[i]) - 40)):
                if all_steps[i][j] != all_steps[0][j]:
                    return name, False, f'step {j} of player {i + 1} is another one'
        return name, True, f'{length} steps, player {count}: {len(all_steps[-1])}'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--data', required=True)
    parser.add_argument('--only', action='append')
    parser.add_argument('--port', type=int, default=28100)
    parser.add_argument('command', nargs='+')
    args = parser.parse_args()
    names = args.only or list(TESTS)
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        for name, ok, text in pool.map(lambda n: test(n, args.command, args.data, args.port + list(TESTS).index(n)), names):
            failed += not ok
            print(f'{"ok  " if ok else "FAIL"} {name}: {text}', flush=True)
    sys.exit(1 if failed else 0)


main()
