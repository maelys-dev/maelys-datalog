"""Build the four pinned revisions, then replay the targeted Mac protocol."""
from pathlib import Path
import importlib.metadata
import json
import os
import platform
import shutil
import subprocess
import sys
import tarfile

ROOT = Path.cwd()
REPO = Path(sys.argv[1]).resolve()
sys.path.insert(0, str(ROOT / "harness"))
import python_perf as perf

roles = {
    "v0.28.0": "a584559a8aabb5601fc5de19b758b7122431f3c5",
    "226": "ae3d950248588d0faa7721c7bc950a34b3d96c38",
    "227": "308a247f926fbbef9ffa85ca6d5d13d80ba52af6",
    "228": "1dc98c9c0f191a7810c0594d680bb829f899884f",
}
assert platform.system() == "Linux" and platform.machine() == "x86_64"
assert sys.version_info[:3] == (3, 12, 12)
assert not any(os.environ.get(name) for name in (
    "MALLOC_TRIM_THRESHOLD_", "MALLOC_TOP_PAD_", "GLIBC_TUNABLES", "LD_PRELOAD",
    "PYTHONHOME",
))
# setup-python exposes its own libpython directory on the hosted runner.
# Verify the native extension linkage independently for each build below.
assert os.environ.get("LD_LIBRARY_PATH", "") in ("", str(Path(sys.prefix) / "lib"))
compiler = shutil.which("clang-18")
assert compiler
assert perf.command(["git", "-C", REPO, "rev-parse", "v0.28.0^{commit}"]) == roles["v0.28.0"]
metadata = dict(
    roles=roles, config="SMALL-default", platform=platform.platform(),
    machine=platform.machine(), python=sys.version, compiler=compiler,
    clang=perf.command([compiler, "--version"]), cmake=perf.command(["cmake", "--version"]),
    packages={name: importlib.metadata.version(name) for name in ("cffi", "pycparser", "setuptools")},
    host=perf.host_description(),
    runner={name: os.environ.get(name) for name in ("GITHUB_RUN_ID", "GITHUB_RUN_ATTEMPT", "GITHUB_SHA", "RUNNER_NAME", "ImageOS", "ImageVersion")},
    harness={p.name: perf.sha256(p) for p in sorted((ROOT / "harness").glob("*.py"))},
    builder_sha256=perf.sha256(__file__), builds={},
)
assert metadata["packages"] == {"cffi": "2.0.0", "pycparser": "2.23", "setuptools": "80.9.0"}
for i, (role, sha) in enumerate(roles.items()):
    assert perf.command(["git", "-C", REPO, "rev-parse", f"{sha}^{{commit}}"]) == sha
    if i:
        assert perf.command(["git", "-C", REPO, "rev-parse", f"{sha}^"]) == tuple(roles.values())[i-1]
    source = ROOT / "source" / sha
    source.mkdir(parents=True)
    with subprocess.Popen(["git", "-C", REPO, "archive", sha], stdout=subprocess.PIPE) as process:
        with tarfile.open(fileobj=process.stdout, mode="r|") as archive:
            archive.extractall(source, filter="data")
        assert process.wait() == 0
    for name, expected in metadata["harness"].items():
        assert perf.sha256(source / "bench" / name) == expected, (sha, name)
    dst = ROOT / "builds" / sha
    with (ROOT / "build-logs" / f"{sha}.log").open("w") as log:
        package, hashes = perf.build(source, dst, "SMALL-default", compiler, log)
    cache = (dst / "build" / "CMakeCache.txt").read_text().splitlines()
    assert "MAELYS_DATALOG_PROFILE_LARGE:BOOL=OFF" in cache
    assert "CMAKE_BUILD_TYPE:STRING=" in cache
    native = package / "maelys_datalog/libmaelys_datalog_shared.so"
    extension, = (package / "maelys_datalog").glob("_maelys_cffi*.so")
    assert perf.sha256(native) == perf.sha256(dst / "sdk/lib/libmaelys_datalog_shared.so")
    linkage = perf.command(["ldd", extension])
    assert str(native) in linkage, linkage
    metadata["builds"][role] = dict(path=str(package), files=hashes, linkage=linkage)
    print(f"{role} {sha} built and verified", flush=True)
(ROOT / "build-metadata.json").write_text(json.dumps(metadata, indent=2) + "\n")
