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
        section = source[source.index("export GOW2018_INLINE_CONSTANTS="):
                         source.index("export GOW2018_FILTER_GEOMETRY=")]
        script = """set -eu
runtime=$1
setting() {
  case "$1" in
    gow2018_experimental_parallel) echo 1 ;;
    gow2018_prefetch) echo "$prefetch" ;;
    gow2018_test_*) eval "echo \\$${1#gow2018_test_}" ;;
    *) echo 1 ;;
  esac
}
while read const1k upload batch4 pipe labels ib urgent prefetch; do
LD_LIBRARY_PATH=$runtime/lib
""" + section + """
echo "result ${LD_LIBRARY_PATH%%:*} $GOW2018_CONST1K $GOW2018_UPLOAD $GOW2018_BATCH4 $GOW3_DRAW_PIPE $GOW2018_LABELS $GOW2018_IB $GOW2018_URGENT"
done
"""
        with tempfile.TemporaryDirectory() as temp:
            variant = pathlib.Path(temp) / "parallel"
            variant.mkdir()
            (variant / "libgow3gpu.so").touch()
            cases = list(itertools.product((0, 1), repeat=8))
            out = subprocess.check_output(["sh", "-c", script, "test", temp], text=True,
                                          input="".join(" ".join(map(str, c))+"\n" for c in cases))
            results = [x.split()[1:] for x in out.splitlines() if x.startswith("result ")]
            self.assertEqual(len(results), len(cases))
            for case, result in zip(cases, results):
                c, u, b, p, l, i, a, f = case
                expected = [c, u, b*f, p, p*l, p*i, p*a*f]
                lib = variant if any(expected) else pathlib.Path(temp) / "lib"
                self.assertEqual(result, [str(lib), *map(str, expected)], case)
