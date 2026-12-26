#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Check that the explanation tests detect targeted regressions under ASan/UBSan."""
import argparse
import difflib
import json
import os
from pathlib import Path
import resource
import signal
import subprocess


ROOT = Path(__file__).resolve().parents[1]
RUNTIME = Path("src/runtime/maelys_datalog_runtime.c")
WRITER = Path("src/runtime/maelys_datalog_explanation_json.inc")
SESSION_TEST = ROOT / "tests/test_maelys_datalog_session_explanations.c"
CONTEXT_TEST = ROOT / "tests/test_maelys_datalog_context.c"
MUTATIONS = (
    (
        "cached_guard_removed", RUNTIME, SESSION_TEST,
        "    else rc = explanation_available(result, kind);\n"
        "    if (!rc) rc = cached_explain((maelys_datalog_result_t *)result, kind,",
        "    if (!rc) rc = cached_explain((maelys_datalog_result_t *)result, kind,",
        ("pending_json_contract", "MAELYS_DATALOG_STATUS_INVALID_STATE"),
    ),
    (
        "invalid_utf8_accepted", WRITER, SESSION_TEST,
        "if (!s || !maelys_utf8_validate((const unsigned char *)s, strlen(s))) {",
        "if (!s) {",
        ("invalid_utf8_contract", "MAELYS_DATALOG_STATUS_INVALID_FIELD"),
    ),
    (
        "numeric_filter_kind", WRITER, CONTEXT_TEST,
        "proof_string(w, filter->name);", "proof_number(w, kind);",
        ('strstr(text, "\\"filterKind\\":\\"gate\\"")',),
    ),
    (
        "global_filter_catalog", WRITER, CONTEXT_TEST,
        "maelys_datalog_filter_by_kind_in(w->modules, (maelys_datalog_filter_kind_t)kind);",
        "maelys_datalog_filter_by_kind_in(NULL, (maelys_datalog_filter_kind_t)kind);",
        ("maelys_datalog_prepared_explanation_write_json_v1(prepared, text, sizeof(text), &required)",),
    ),
    (
        "zero_based_json_rule_id", WRITER, CONTEXT_TEST,
        "proof_number(w, step.rule_id);", "proof_number(w, step.rule_id - 1u);",
        ("strstr(text, rule_key)",),
    ),
)


def run(command, log, *, env=None):
    with log.open("w") as stream:
        return subprocess.run(command, cwd=ROOT, env=env, stdout=stream, stderr=subprocess.STDOUT).returncode


def checked_run(command, log):
    if run(command, log):
        raise RuntimeError(f"Build or baseline failed. See {log}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--profile", choices=("SMALL", "LARGE"), required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    out = args.output.resolve()
    if out.is_relative_to(ROOT):
        parser.error("evidence must stay outside the checkout")
    out.mkdir(parents=True, exist_ok=False)
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    flags = [
        "-D_POSIX_C_SOURCE=200809L", "-O1", "-g", "-UNDEBUG", "-fsanitize=address,undefined",
        "-fno-sanitize-recover=all", "-fno-omit-frame-pointer",
    ]
    build = out / "build"
    checked_run([
        "cmake", "-S", ROOT, "-B", build, "-DBUILD_TESTING=ON",
        "-DCMAKE_C_COMPILER=clang", "-DCMAKE_BUILD_TYPE=Debug",
        "-DCMAKE_C_EXTENSIONS=OFF",
        f"-DCMAKE_C_FLAGS={' '.join(flags)}",
        "-DMAELYS_DATALOG_PROFILE_LARGE=" + ("ON" if args.profile == "LARGE" else "OFF"),
    ], out / "configure.log")
    checked_run([
        "cmake", "--build", build, "--parallel", "4", "--target",
        "test_session_explanations", "test_context_static",
    ], out / "build.log")
    for target in ("test_session_explanations", "test_context_static"):
        checked_run([build / target], out / f"{target}.log")
    print(f"{args.profile} baseline PASS", flush=True)

    if args.profile == "LARGE":
        flags.append("-DMAELYS_DATALOG_PROFILE_LARGE")
    # A witness can exit at its assertion before releasing its fixtures.
    mutant_env = dict(os.environ, ASAN_OPTIONS="detect_leaks=0:halt_on_error=1",
                      UBSAN_OPTIONS="halt_on_error=1")
    results = []
    for name, file, witness, old, new, markers in MUTATIONS:
        directory = out / name
        target = directory / file
        target.parent.mkdir(parents=True)
        before = (ROOT / file).read_text()
        if before.count(old) != 1:
            raise RuntimeError(f"{name}: expected exactly one mutation site in {file}")
        after = before.replace(old, new)
        target.write_text(after)
        (directory / "mutation.patch").write_text("".join(difflib.unified_diff(
            before.splitlines(keepends=True), after.splitlines(keepends=True),
            fromfile=str(file), tofile=str(file),
        )))
        # The session test includes the runtime itself with allocation guards.
        # The context test links a replacement runtime with the public SDK.
        if witness == SESSION_TEST:
            sources = [witness, build / "libmaelys_allocation_guard.a"]
        else:
            sources = [
                witness, ROOT / RUNTIME, build / "libexample_compiler_modules.a",
                build / "libmaelys_datalog.a", "-pthread",
            ]
        binary = directory / "witness"
        checked_run([
            "clang", "-std=c11", *flags, "-I", directory, "-I", ROOT, "-I", ROOT / "include",
            *sources, "-o", binary,
        ], directory / "build.log")
        log = directory / "run.log"
        code = run([binary], log, env=mutant_env)
        output = log.read_text()
        expected_exit = -signal.SIGABRT if witness == SESSION_TEST else 1
        detected = (code == expected_exit and all(marker in output for marker in markers)
                    and not any(error in output for error in ("Sanitizer", "runtime error:")))
        results.append({"name": name, "exit_code": code, "detected": detected})
        print(f"{args.profile} {name} {'DETECTED' if detected else f'FAILED ({log})'}", flush=True)
    (out / "results.json").write_text(json.dumps(results, indent=2) + "\n")
    if not all(result["detected"] for result in results):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
