"""Convert a complete set of fixed-duty RUNxxxx.TXT logs without rewriting the raw data."""
from pathlib import Path
from tempfile import TemporaryDirectory
import argparse
import numpy as np
import pandas as pd
from train_svm import windows, LABELS, DATA

def convert(folder, output):
    paths=sorted(p for p in folder.iterdir() if p.is_file() and p.name.upper().startswith('RUN') and p.suffix.lower()=='.txt')
    if len(paths)!=21:
        raise ValueError('Expected one folder with exactly 21 fixed-duty RUN files')
    records=[]
    for path in paths:
        a=pd.read_csv(path,sep='\t')
        if (len(a)!=3200 or not a.run_id.eq(path.stem.upper()).all() or not a['mode'].eq('FIXED').all()
            or not a.zemin_gercek.isin(LABELS).all() or a.zemin_gercek.nunique()!=1
            or not np.array_equal(a.ornek_no,np.arange(1,3201))):
            raise ValueError(f'Invalid or unlabeled fixed run: {path}')
        u=a.pwm_sol_pct
        duty=u.iloc[-1]
        if (not u.eq(a.pwm_sag_pct).all() or duty not in (30,50,75) or not u.between(0,duty).all()
            or not u.is_monotonic_increasing or not u.tail(400).eq(duty).all()):
            raise ValueError(f'Cannot determine stable target duty: {path}')
        a['pwm_applied_sol_pct']=u.copy()
        a['pwm_applied_sag_pct']=a.pwm_sag_pct.copy()
        a['pwm_sol_pct']=a['pwm_sag_pct']=int(duty)
        a['asama']='SINIFLANDIRMA'
        a['strateji']='EGITIM_TEST'
        a['yontem']=a['zemin_tahmin']='-'
        for axis in ('ax','ay','az'):
            a[axis+'_g']=(a[axis+'_raw_int8']*.072).round(3)
        records.append(a)
    merged=pd.concat(records,ignore_index=True)
    cols=list(pd.read_csv(DATA,sep='\t',nrows=0).columns)+['pwm_applied_sol_pct','pwm_applied_sag_pct']
    with TemporaryDirectory() as tmp:
        f=Path(tmp)/'validated.tsv'
        merged[cols].to_csv(f,sep='\t',index=False)
        if len(list(windows(f)))!=315:
            raise ValueError('Invalid window count')
        with output.open('xb') as target:
            target.write(f.read_bytes())
    print('Saved',output)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('folder',type=Path)
    p.add_argument('output',type=Path)
    args=p.parse_args()
    convert(args.folder,args.output)
