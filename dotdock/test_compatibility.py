"""Explicit DotDock compatibility profile; full upstream results must also be reviewed."""
import json,pathlib,re,subprocess,sys
root=pathlib.Path(__file__).resolve().parent
record=json.loads((root/'fixtures/legacy-mode-exclusions.json').read_text())
print(record['reason'],flush=True)
pattern='^('+ '|'.join(re.escape(name) for name in record['tests']) +')$'
sys.exit(subprocess.call(['ctest','--test-dir',sys.argv[1] if len(sys.argv)>1 else 'build/sim','--output-on-failure','-j4','-E',pattern]))
