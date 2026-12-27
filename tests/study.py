"""Regression checks for the paper and slides, independent of the fitting code."""
import json
from pathlib import Path
import pandas as pd
from hashlib import sha256
base=Path(__file__).resolve().parents[1]
r=base/'results'
assert sha256((base/'data/LIS302DL_400Hz_21.txt').read_bytes()).hexdigest()=='13265bc0300acc7e75ece04931752e6b7521e378d1609bdea0561af561be3a41'
a=pd.read_csv(r/'run_inventory.csv')
assert len(a)==21 and a.samples.eq(3200).all() and a.windows.eq(15).all()
assert a.surface.value_counts().to_dict()=={'PARKE':10,'PARKE_KUM':10,'PARKE_CAKIL':1}
b=pd.read_csv(r/'fold_predictions.csv')
assert len(b)==300 and b.run_id.nunique()==20 and set(b.true)=={0,1}
assert b.groupby('run_id').size().eq(15).all()
assert not b.duplicated(['run_id','start_index']).any()
for key,counts in {'threshold':[[130,20,0],[6,139,5]],'SVM':[[150,0,0],[0,149,1]]}.items():
    assert pd.crosstab(b.true,b[key]).reindex(index=[0,1],columns=[0,1,2],fill_value=0).values.tolist()==counts
assert pd.read_csv(r/'ablation.csv').correct.tolist()==[269,299,240,258,299,299,299,295,298]
assert pd.read_csv(r/'by_pwm.csv')[['pwm_pct','windows','threshold_errors','svm_errors']].values.tolist()==[[30,90,6,1],[50,105,0,0],[75,105,25,0]]
g=json.loads((r/'gravel_holdout.json').read_text())
assert (g['fit_windows'],g['gravel_fit_windows'],g['evaluated_windows'],g['correct'])==(307,7,5,3)
assert pd.read_csv(r/'gravel_windows.csv').prediction.tolist()==['PARKE_KUM','PARKE_CAKIL','PARKE_CAKIL','PARKE_KUM','PARKE_CAKIL']
print('OK: 21 runs, 67200 samples, 315 windows, 269/300, 299/300, gravel 3/5')
