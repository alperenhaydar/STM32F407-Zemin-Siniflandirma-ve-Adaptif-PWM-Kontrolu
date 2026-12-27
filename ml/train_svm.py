#!/usr/bin/env python3
"""Train a reproducible 3-surface LinearSVC on 400 Hz LIS302DL tab-delimited logs.
Exports a small float32 linear model for STM32F407.
Final fit on 21 runs. Run analyze.py and gravel_holdout.py for evaluation.
"""
import argparse, csv, json, pathlib
import numpy as np
import pandas as pd
from scipy.signal import welch
from sklearn.pipeline import make_pipeline
from sklearn.preprocessing import StandardScaler
from sklearn.svm import LinearSVC
from joblib import dump

FS = 400
WINDOW = 400
HOP = 200
FEAT_NAMES = ['rms_g', 'kurtosis_pearson','band_5_25_g2','band_25_70_g2','band_70_150_g2','band3_over_band12','spectral_flatness_5_150']
LABELS = ['PARKE','PARKE_KUM','PARKE_CAKIL']

def extract_features(raw_g):
    x = np.asarray(raw_g,dtype=np.float64)
    z=x-x.mean()
    m2 = np.mean(z*z)
    rms=np.sqrt(m2)
    kurt = np.mean(z**4)/(m2*m2+1e-20)
    f,psd=welch(z,fs=FS,window='hann',nperseg=256,noverlap=128,detrend='constant',scaling='density',return_onesided=True)
    df=FS/256
    def band(lo,hi): return float(np.sum(psd[(f>=lo)&(f<hi)])*df)
    b1,b2,b3=band(5,25),band(25,70),band(70,150)
    ratio=b3/(b1+b2+1e-10)
    v=psd[(f>=5)&(f<150)] + 1e-12
    flat=float(np.exp(np.mean(np.log(v)))/np.mean(v))
    return np.array([rms,kurt,b1,b2,b3,ratio,flat],dtype=np.float64)

ROOT = pathlib.Path(__file__).resolve().parents[1]
DATA = ROOT / 'data/LIS302DL_400Hz_21.txt'

def windows(path):
    df = pd.read_csv(path, sep='\t')
    plan={'PARKE':(3,3,4),'PARKE_KUM':(3,4,3),'PARKE_CAKIL':(1,0,0)}
    if len(df)!=67200 or df.isna().any().any() or df.run_id.nunique()!=21:
        raise ValueError('Expected 21 complete runs and 67200 samples')
    if not df.strateji.eq('EGITIM_TEST').all():
        raise ValueError('Unexpected strategy')
    distribution=df.drop_duplicates('run_id').groupby(['zemin_gercek','pwm_sol_pct']).size().to_dict()
    if distribution!={(label,pwm):n for label,counts in plan.items() for pwm,n in zip((30,50,75),counts) if n}:
        raise ValueError('Surface/PWM counts differ from the study')
    for axis in ('ax','ay','az'):
        raw=df[axis+'_raw_int8'].to_numpy()
        if not np.array_equal(raw,raw.astype(np.int8)) or not np.allclose(raw*.072,df[axis+'_g']):
            raise ValueError('Invalid raw data or scaling on '+axis)
    for name, group in df.groupby('run_id', sort=True):
        g = group.sort_values('ornek_no')
        if (len(g) != 3200 or not np.array_equal(g.ornek_no, np.arange(1,3201))
                or not g.asama.eq('SINIFLANDIRMA').all()
                or not g.zemin_gercek.isin(LABELS).all() or g.zemin_gercek.nunique()!=1
                or not g.pwm_sol_pct.eq(g.pwm_sag_pct).all() or g.pwm_sol_pct.nunique()!=1):
            raise ValueError(f'Invalid run: {name}')
        raw = g.az_raw_int8.to_numpy()
        if not np.array_equal(raw,raw.astype(np.int8)) or not np.allclose(raw*.072,g.az_g):
            raise ValueError(f'Invalid Z axis: {name}')
        for start in range(0,len(raw)-WINDOW+1,HOP):
            yield (name,g.zemin_gercek.iloc[0],int(g.pwm_sol_pct.iloc[0]),start,
                   raw[start:start+WINDOW].astype(np.int8))

def export_header(model,out):
    sc,model = model.steps[0][1],model.steps[1][1]
    classes = model.classes_
    if list(classes)!=sorted(LABELS):
        raise ValueError('All three classes required for the firmware')
    def flt(v): return f'{np.float32(v):.9e}f'
    with (out/'svm_model.h').open('w',encoding='utf-8') as f:
        f.write('''/* STM32F407 - exported LinearSVC model (source: train_svm.py).\n * Classifier is not sensor/FFT code: call after extracting all 7 matching features.\n * No claims about hardware testing or original data provenance.\n */\n#ifndef LIS302DL_SVM_MODEL_H\n#define LIS302DL_SVM_MODEL_H\n#define SVM_FEATURE_COUNT 7\n#define SVM_CLASS_COUNT 3\n#define SVM_FS_HZ 400\n#define SVM_WINDOW_LEN 400\n#define SVM_HOP_LEN 200\n/* Output enum order matches these class names. */\n''')
        f.write('static const char* const svm_class_labels[3] = {'+','.join('"'+s+'"' for s in classes)+'};\n')
        f.write('static const float svm_feature_mean[7] = {'+','.join(map(flt,sc.mean_))+'};\n')
        f.write('static const float svm_feature_scale[7] = {'+','.join(map(flt,sc.scale_))+'};\n')
        f.write('static const float svm_weights[3][7] = {\n')
        for w in model.coef_:f.write('  {'+','.join(map(flt,w))+'},\n')
        f.write('};\nstatic const float svm_biases[3] = {'+','.join(map(flt,model.intercept_))+'};\n')
        f.write('''/* Returns class index in svm_class_labels, or -1 for nonfinite features.\n * Alternative optimization: precompute (w/sigma) and intercept offset. */\nstatic inline int svm_predict_from_features(const float x[7]) {\n    if (!x) return -1;\n    float z[7];\n    for (int k=0;k<7;k++) {\n        /* Simple overflow or NaN rejection without libc dependencies. */\n        if (!(x[k] == x[k]) || x[k] > 1e20f || x[k] < -1e20f) return -1;\n        z[k] = (x[k]-svm_feature_mean[k])/svm_feature_scale[k];\n    }\n    float best = -3.402823466e38f; int idx=-1;\n    for(int c=0;c<3;c++) {\n        float score=svm_biases[c];\n        for(int k=0;k<7;k++) score+=svm_weights[c][k]*z[k];\n        if(score>best){best=score;idx=c;}\n    }\n    return idx;\n}\nstatic inline int pwm_target_from_svm_class(int cls) {\n    if (cls<0 || cls>=3) return 0;  /* fault-safe stop */\n    /* label order alphabetical: PARKE, PARKE_CAKIL, PARKE_KUM */\n    switch(cls) {\n        case 0: return 75;\n        case 1: return 30;\n        case 2: return 50;\n        default: return 0;\n    }\n}\n#endif\n''')

def main():
    import hashlib
    import shutil
    import sklearn
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=pathlib.Path,default=ROOT/'models/model21')
    parser.add_argument('--install',action='store_true',help='Update firmware header')
    args=parser.parse_args()
    out=args.output
    out.mkdir(parents=True,exist_ok=True)
    records=list(windows(DATA))
    X=np.array([extract_features(r[-1]*.072) for r in records])
    y=np.array([r[1] for r in records])
    counts={s:len({r[0] for r in records if r[1]==s}) for s in LABELS}
    if counts!=dict(zip(LABELS,[10,10,1])) or len(records)!=315:
        raise ValueError('Expected 10/10/1 complete runs')
    clf=make_pipeline(StandardScaler(),LinearSVC(C=1.0,dual=False,max_iter=30000,random_state=42))
    clf.fit(X,y)
    export_header(clf,out)
    if args.install:
        shutil.copyfile(out/'svm_model.h',ROOT/'firmware/Core/Inc/svm_model.h')
    dump(clf,out/'model.joblib')
    with (out/'window_features.csv').open('w',newline='',encoding='utf-8') as f:
        writer=csv.writer(f)
        writer.writerow(['run_id','label','pwm_pct','start_index',*FEAT_NAMES])
        for rec,vec in zip(records,X):
            writer.writerow([*rec[:4],*vec])
    sc,svc=clf.steps[0][1],clf.steps[1][1]
    report=dict(source=DATA.name,sha256=hashlib.sha256(DATA.read_bytes()).hexdigest(),
        provenance='21 classification runs. See data/PROVENANCE.md',runs=counts,train_windows=len(y),test_windows=0,
        accuracy=None,note='Final fit only. Separate evaluation in results/ablation.csv and results/gravel_holdout.json.',
        sample_rate_hz=FS,window=WINDOW,hop=HOP,features=FEAT_NAMES,sklearn=sklearn.__version__,
        classes=svc.classes_.tolist(),means=sc.mean_.tolist(),scales=sc.scale_.tolist(),
        weights=svc.coef_.tolist(),biases=svc.intercept_.tolist())
    (out/'training_report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print('Trained on',counts,'runs,',len(y),'windows. No held-out test.')

if __name__=='__main__':
    main()
