"""Test the actual launcher's renderer choice, including legacy preferences."""
import itertools
import pathlib
import subprocess
import tempfile
import unittest


class Experiments(unittest.TestCase):
    def test_selection(self):
        root = pathlib.Path(__file__).resolve().parents[1]
        source = (root / "tools/android/bionic/run-bionic.sh").read_text()
        section = source[source.index("export GOW3_READBACK_LINEAR="):
                         source.index("export GOW2018_FILTER_GEOMETRY=")]
        script = """set -eu
runtime=$1
setting() {
  case "$1" in
    gow2018_light_mask) echo "$mask_in" ;;
    gow2018_readback_mode) echo "$mode" ;;
    gow2018_linear_images) echo "$linear" ;;
    gow2018_async_fault) echo "$fault" ;;
    gow2018_experimental_parallel) echo 1 ;;
    gow2018_prefetch) echo "$prefetch" ;;
    gow2018_test_*) eval "echo \\$${1#gow2018_test_}" ;;
    *) echo 1 ;;
  esac
}
while read const1k upload batch4 pipe labels ib urgent prefetch mode linear fault mask_in; do
LD_LIBRARY_PATH=$runtime/lib
""" + section + """
echo "result ${LD_LIBRARY_PATH%%:*} $GOW2018_CONST1K $GOW2018_UPLOAD $GOW2018_BATCH4 $GOW3_DRAW_PIPE $GOW2018_LABELS $GOW2018_IB $GOW2018_URGENT $GOW3_READBACKS $GOW3_READBACK_LINEAR $GOW2018_ASYNC_FAULT $GOW2018_PREFETCH $GOW2018_BALANCED $GOW2018_LIGHT_MASK"
done
"""
        with tempfile.TemporaryDirectory() as temp:
            variant = pathlib.Path(temp) / "parallel"
            variant.mkdir()
            (variant / "libgow3gpu.so").touch()
            cases = [(*c,1,1,0,3) for c in itertools.product((0, 1), repeat=8)]
            cases.extend((*opts, m, l, a, mask) for opts in [(0,0,0,0,0,0,0,1),(0,0,1,1,1,1,1,1)]
                         for m,l,a,mask in itertools.product((0,1,2,3,4,5,9),(0,1),(0,1),range(-1,17)))
            out = subprocess.check_output(["sh", "-c", script, "test", temp], text=True,
                                          input="".join(" ".join(map(str, c))+"\n" for c in cases))
            results = [x.split()[1:] for x in out.splitlines() if x.startswith("result ")]
            self.assertEqual(len(results), len(cases))
            for case, result in zip(cases, results):
                c, u, b, p, l, i, a, f, m, linear, fault, mask = case
                if m != 5: mask = 0
                else:
                    m = 0
                    if not 0 <= mask <= 15: mask = 3
                balanced = int(m == 3)
                if m not in (0,1,2): m = 1
                if m != 1: f = 0
                if not m: fault = 0
                expected = [c, u, b*f, p, p*l, p*i, p*a*f]
                lib = variant if any(expected) or fault or balanced or mask else pathlib.Path(temp) / "lib"
                expected.extend([m,linear,fault,f,balanced,mask])
                self.assertEqual(result, [str(lib), *map(str, expected)], case)
