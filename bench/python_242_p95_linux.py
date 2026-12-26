"""Recheck the #242 cycle p95 on the original runner CPU model."""

import argparse
import importlib.metadata
import json
import os
from pathlib import Path
import platform
import re
from shutil import which
import subprocess
import sys

REPO = Path(__file__).resolve().parents[1]

from python_perf import (HARNESS_FILES, build, command, compare, host_description,
                         schedule, screen_with_null, sha256, statistic)
from python_telemetry import validate as validate_telemetry
from python_workload import PHASES

CONFIG = 'SMALL-default'
CASE = '7-symbol-prepared'
COMMITS = {
    'release': 'd4b4b7a9ad8935e91b04a5f991e317374fd6e323',
    'parent': 'f737a01544e48ac143dd602a731d677ad9dd61e6',
    'head': 'a492b718c765fba5819b6275658b972795a3d834',
}
SAMPLES = 501
WARMUP = 50
ROLES = ['release', 'parent', 'head', 'release_null', 'parent_null', 'head_null']
CPU = re.compile(r'AMD EPYC 7763(?: .*)?')
WORKLOAD = Path(__file__).with_name('python_workload.py')


def cpu_model(host):
    fields = {row['field']: row['data'] for row in json.loads(host['lscpu'])['lscpu']}
    return fields.get('Model name:', '')


def check_environment():
    if platform.system() != 'Linux' or platform.machine() != 'x86_64':
        raise SystemExit('This replay requires Linux x86-64')
    host = host_description()
    model = cpu_model(host)
    if not CPU.fullmatch(model):
        raise SystemExit(f'This replay requires AMD EPYC 7763, got {model}')
    if sys.version_info[:3] != (3, 12, 12):
        raise SystemExit('This replay requires CPython 3.12.12')
    if any(os.environ.get(name) for name in (
        'MALLOC_TRIM_THRESHOLD_', 'MALLOC_TOP_PAD_', 'GLIBC_TUNABLES', 'LD_PRELOAD', 'PYTHONHOME'
    )):
        raise SystemExit('Unexpected environment override')
    if os.environ.get('LD_LIBRARY_PATH', '') not in ('', str(Path(sys.prefix) / 'lib')):
        raise SystemExit('Unexpected native library search path')
    return host


def build_all(output, compiler):
    consumers, hashes = {}, {}
    if command(['git', 'rev-parse', 'v0.28.1^{commit}'], cwd=REPO) != COMMITS['release']:
        raise ValueError('The release tag does not resolve to the expected commit')
    for role, revision in COMMITS.items():
        print('build', role, revision, flush=True)
        here = output / role
        source = here / 'source'
        source.mkdir(parents=True)
        archive = here / 'source.tar'
        with archive.open('wb') as stream:
            subprocess.run(['git', 'archive', revision], cwd=REPO, stdout=stream, check=True)
        subprocess.run(['tar', '-xf', archive, '-C', source], check=True)
        archive.unlink()
        destination = here / CONFIG
        destination.mkdir()
        with (destination / 'build.log').open('w') as log:
            consumers[role], hashes[role] = build(source, destination, CONFIG, compiler, log)
        native = consumers[role] / 'maelys_datalog'
        extensions = list(native.glob('_maelys_cffi*.so'))
        if len(extensions) != 1:
            raise ValueError(f'Expected one CFFI extension for {role}')
        linkage = command(['ldd', extensions[0]])
        (destination / 'ldd.txt').write_text(linkage + '\n')
        library = native / 'libmaelys_datalog_shared.so'
        match = re.search(r'libmaelys_datalog_shared[^ ]*\s+=>\s+(\S+)', linkage)
        if not match or Path(match[1]).resolve() != library.resolve() or 'not found' in linkage:
            raise ValueError(f'Unexpected native SDK linkage for {role}: {linkage}')
        cache = (destination / 'build' / 'CMakeCache.txt').read_text().splitlines()
        for wanted in ('MAELYS_DATALOG_PROFILE_LARGE:BOOL=OFF', 'CMAKE_BUILD_TYPE:STRING='):
            if wanted not in cache:
                raise ValueError(f'missing {wanted} in {role}')
    return consumers, hashes


def measure_block(directory, roles, consumers, expected_output):
    directory.mkdir()
    samples = {role: {} for role in roles}
    order = schedule(roles, counterbalanced=True)
    for role, pass_name in order:
        consumer = consumers[role.removesuffix('_null')]
        env = dict(os.environ, PYTHONPATH=str(consumer), PYTHONHASHSEED='0',
                   PYTHONDONTWRITEBYTECODE='1')
        raw = subprocess.check_output([
            sys.executable, '-B', str(WORKLOAD),
            CASE, '--samples', str(SAMPLES), '--warmup', str(WARMUP), '--telemetry',
        ], cwd=directory, env=env)
        row = json.loads(raw)
        if (row['case'], row['request_repetitions'], row['output_sha256']) != (CASE, 1, expected_output):
            raise ValueError(f'unexpected workload output for {role}/{pass_name}')
        validate_telemetry(row, SAMPLES, WARMUP)
        (directory / f'{role}-{pass_name}.json').write_bytes(raw)
        samples[role][pass_name] = {f'{CONFIG}/{CASE}/{p}': row['samples'][p] for p in PHASES}
    return order, samples


def summarize(samples):
    # The repository's rule both selects the statistic from the reference's
    # A/A samples and applies the independent identical-binary control.
    pairs = [('parent', 'release'), ('head', 'release'), ('head', 'parent')]
    out = {}
    for candidate, reference in pairs:
        rows = compare(samples, candidate, (reference,))
        null_rows = compare(samples, reference + '_null', (reference,))
        screened = screen_with_null(rows, null_rows)
        for row in screened:
            key, metric = row['scenario'], row['metric']
            row['reference_us'] = [statistic(samples[reference][f'ab{i}'][key], metric) / 1000
                                   for i in range(2)]
            row['candidate_us'] = [statistic(samples[candidate][f'ab{i}'][key], metric) / 1000
                                   for i in range(2)]
        out[f'{candidate} vs {reference}'] = screened
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    host = check_environment()
    compiler = which('clang-18')
    if compiler is None:
        raise SystemExit('clang-18 is required')
    output = args.output.resolve()
    output.mkdir()
    consumers, hashes = build_all(output, compiler)
    expected_output = '3dce59452e7d202bdc298a64df31b14b26a3e3a11ddfcb1a618051e059cd219c'
    report = dict(config=CONFIG, case=CASE, commits=COMMITS, samples=SAMPLES, warmup=WARMUP,
                  python=sys.version, platform=platform.platform(),
                  compiler=command([compiler, '--version']), host=host,
                  cmake=command(['cmake', '--version']),
                  packages={name: importlib.metadata.version(name)
                            for name in ('cffi', 'pycparser', 'setuptools')},
                  runner={name: os.environ.get(name) for name in
                          ('GITHUB_RUN_ID', 'GITHUB_RUN_ATTEMPT', 'GITHUB_SHA', 'RUNNER_NAME',
                           'ImageOS', 'ImageVersion')},
                  build_hashes=hashes, output_sha256=expected_output,
                  harness_hashes={name: sha256(REPO / name) for name in HARNESS_FILES},
                  blocks=[])
    for num, roles in enumerate([ROLES, list(reversed(ROLES))], 1):
        print('measure block', num, flush=True)
        order, samples = measure_block(output / f'block-{num}', roles, consumers, expected_output)
        rows = summarize(samples)
        report['blocks'].append(dict(order=order, rows=rows))
        for pair, entries in rows.items():
            for row in entries:
                if row['scenario'].endswith(('/total', '/solve')):
                    print(pair, row['scenario'].split('/')[-1], row['metric'],
                          'reference_us', row['reference_us'], 'candidate_us', row['candidate_us'],
                          'delta %', [round(x * 100, 4) for x in row['delta']],
                          'A/A %', round(row['aa_floor'] * 100, 4), 'null %', round(row['null_band'] * 100, 4),
                          row['screening'], flush=True)
    path = output / 'replay.json'
    path.write_text(json.dumps(report, indent=2) + '\n')
    print('report sha256', sha256(path), flush=True)


if __name__ == '__main__':
    main()
