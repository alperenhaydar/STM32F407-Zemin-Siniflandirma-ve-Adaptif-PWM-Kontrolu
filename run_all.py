"""Rebuild the study outputs from the 21-run input. Add --host for GCC tests."""
from pathlib import Path
import subprocess,sys,argparse
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--host',action='store_true')
args=parser.parse_args()
root=Path(__file__).resolve().parent
tasks=['ml/train_svm.py','ml/analyze.py','ml/gravel_holdout.py','tests/study.py','tests/import_check.py']
if args.host: tasks+=['tests/check.py','tests/log_check.py']
for script in tasks:
    subprocess.run([sys.executable,'-B',script],cwd=root,check=True)
