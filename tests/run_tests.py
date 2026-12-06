"""Builds and runs the tests of the FT8XX driver against a fake EVE chip (test_FT8XX.c, and test_FT8XX_only80x.c for the option FT8XX_ONLY_FT80X): python3 tests/run_tests.py [--cc gcc|clang] [--verbose]

The build lines are in the first comment lines of each test (TEST-SOURCES, TEST-INCLUDES and TEST-VARIANTS: the test is built without option and with the variant). The sources are in ../src.
Exit code 0 when every check passed."""
import argparse, glob, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(os.path.dirname(HERE), "src")
WARN = ["-std=gnu11", "-Wall", "-Wextra"]
DEFINES = ["-DUSE_GENERICS_DEFINED", "-DCHECK_NULL_PARAM"]


def parse_meta(path):
    meta = dict(sources=[], variants=[[]])
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if not line.startswith("//"):
                break
            if "TEST-SOURCES:" in line:
                meta["sources"] = line.split("TEST-SOURCES:", 1)[1].split()
            if "TEST-VARIANTS:" in line:
                meta["variants"] = [[]] + [line.split("TEST-VARIANTS:", 1)[1].split()]
    return meta


def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--cc", default="gcc"); ap.add_argument("--verbose", action="store_true"); a = ap.parse_args()
    if not shutil.which(a.cc):
        sys.exit("compiler not found: " + a.cc)
    build = os.path.join(HERE, "_build"); os.makedirs(build, exist_ok=True)
    failed = False
    for file in sorted(glob.glob(os.path.join(HERE, "test_*.c"))):
        meta = parse_meta(file)
        srcs = [file] + [os.path.join(SRC, os.path.basename(s)) for s in meta["sources"]]     # '../FT8XX.c' of the Embarque tree is 'src/FT8XX.c' here
        for variant in meta["variants"]:
            name = os.path.splitext(os.path.basename(file))[0] + ("_variant" if variant else "")
            exe = os.path.join(build, name + (".exe" if os.name == "nt" else ""))
            p = subprocess.run([a.cc] + WARN + DEFINES + variant + ["-I" + HERE, "-I" + SRC] + srcs + ["-o", exe, "-lm"], capture_output=True, text=True)
            log = (p.stdout or "") + (p.stderr or "")
            if p.returncode != 0:
                print("%-24s BUILD ERROR\n%s" % (name, log)); failed = True; continue
            r = subprocess.run([exe], capture_output=True, text=True); lines = r.stdout.splitlines()
            ok = sum(1 for l in lines if l.startswith("  ok  :")); ko = sum(1 for l in lines if l.startswith("  FAIL:")); warn = sum(1 for l in log.splitlines() if " warning:" in l)
            good = r.returncode == 0 and ko == 0
            print("%-24s %s  %d/%d checks, %d warnings" % (name, "PASS" if good else "FAIL", ok, ok + ko, warn))
            if not good or a.verbose:
                print("\n".join(l for l in lines if a.verbose or not l.startswith("  ok  :")))
            failed = failed or not good
    print("RESULT:", "FAILED" if failed else "ALL PASSED")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
