"""Separate within-record analysis. Does not load or modify the deployed model."""
import json
import numpy as np
import pandas as pd
from train_svm import (DATA, ROOT, FS, WINDOW, windows, extract_features,
                       make_pipeline, StandardScaler, LinearSVC)

def main():
    out = ROOT / 'results'
    out.mkdir(exist_ok=True)
    rows = list(windows(DATA))
    gravel = [r for r in rows if r[1]=='PARKE_CAKIL']
    assert len({r[0] for r in gravel}) == 1 and len(gravel)==15
    early = [r for r in gravel if r[3]+WINDOW<=4*FS]
    late = [r for r in gravel if r[3]>=5*FS and r[3]+WINDOW<=8*FS]
    train = [r for r in rows if r[1]!='PARKE_CAKIL'] + early
    assert [r[3] for r in early]==list(range(0,1201,200))
    assert [r[3] for r in late]==list(range(2000,2801,200))
    assert len(train)==307 and early[-1][3]+WINDOW+FS==late[0][3]
    def features(part):
        return np.stack([extract_features(r[4]*0.072) for r in part])
    model=make_pipeline(StandardScaler(), LinearSVC(C=1,dual=False,random_state=42,max_iter=30000))
    model.fit(features(train),[r[1] for r in train])
    x=features(late)
    pred=model.predict(x)
    scores=model.decision_function(x)
    result=pd.DataFrame({'run_id':[r[0] for r in late],
        'first_sample':[r[3]+1 for r in late],'last_sample':[r[3]+WINDOW for r in late],
        'rms_g':x[:,0],'actual':'PARKE_CAKIL','prediction':pred})
    for j,name in enumerate(model.classes_):
        result['score_'+name]=scores[:,j]
    result.to_csv(out/'gravel_windows.csv',index=False)
    summary=dict(run_id=gravel[0][0],scope='within one gravel recording only',
        sample_intervals_zero_based_half_open=[[0,1600],[1600,2000],[2000,3200]],
        fit_windows=len(train),gravel_fit_windows=len(early),excluded_gravel_windows=3,
        evaluated_windows=len(late),correct=int(sum(pred=='PARKE_CAKIL')),
        classes=model.classes_.tolist(),mean=model[0].mean_.tolist(),
        scale=model[0].scale_.tolist(),weights=model[1].coef_.tolist(),bias=model[1].intercept_.tolist())
    (out/'gravel_holdout.json').write_text(json.dumps(summary,indent=2)+'\n')
    print(result.to_string(index=False))

if __name__=='__main__':
    main()
