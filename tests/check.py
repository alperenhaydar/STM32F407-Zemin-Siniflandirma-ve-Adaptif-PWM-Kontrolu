"""Host-side feature and classification consistency test (Python 3.12 + GCC)."""
from pathlib import Path
import io, sys, subprocess, tempfile, hashlib, json
import numpy as np
from joblib import load

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'ml'))
from train_svm import DATA, windows, extract_features

def main():
    core=ROOT/'firmware/Core'
    model_dir=ROOT/'models/model21'
    report=json.loads((model_dir/'training_report.json').read_text())
    assert hashlib.sha256(DATA.read_bytes()).hexdigest()==report['sha256']
    assert (model_dir/'svm_model.h').read_bytes()==(core/'Inc/svm_model.h').read_bytes()
    raw=np.stack([r[-1] for r in windows(DATA)])
    assert raw.shape==(315,400)
    expected=np.stack([extract_features(z*.072) for z in raw])
    clf=load(model_dir/'model.joblib')
    with tempfile.TemporaryDirectory() as tmp:
        exe=Path(tmp)/'test_features.exe'
        subprocess.run(['gcc','-std=c99','-O2','-I',str(core/'Inc'),
                        str(ROOT/'tests/test_features_host.c'),str(core/'Src/svm_features.c'),
                        str(core/'Src/speed_calibration.c'),'-lm','-o',str(exe)],check=True)
        result=subprocess.run([str(exe)],input=raw.tobytes(),capture_output=True,check=True)
    actual=np.loadtxt(io.BytesIO(result.stdout),delimiter=',')
    print('Max absolute feature errors:',np.abs(expected-actual[:,1:]).max(axis=0))
    np.testing.assert_allclose(actual[:,1:],expected,atol=2e-5,rtol=2e-4)
    np.testing.assert_array_equal(clf.classes_[actual[:,0].astype(int)],clf.predict(expected))
    (ROOT/"results"/"host_agreement.json").write_text(json.dumps(dict(windows=len(raw),matched=len(raw),max_abs_error=np.abs(expected-actual[:,1:]).max(axis=0).tolist()),indent=2)+"\n")
    print('315/315 Python and C decisions agree. This is not classification accuracy.')

if __name__=='__main__':
    main()
