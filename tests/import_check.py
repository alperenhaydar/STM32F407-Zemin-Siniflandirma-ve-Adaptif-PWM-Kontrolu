"""Temporary test fixtures exercise the importer. They are never training inputs."""
from pathlib import Path
import sys,tempfile
import pandas as pd
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'ml'))
from import_fixed import convert,DATA
with tempfile.TemporaryDirectory() as folder:
    f=Path(folder)
    for i,(_,g) in enumerate(pd.read_csv(DATA,sep='\t').groupby('run_id'),1):
        a=g[['zemin_gercek','ornek_no','ax_raw_int8','ay_raw_int8','az_raw_int8']].copy()
        a['run_id']=f'RUN{i:04}'
        a['mode']='FIXED'
        a['class_index']=-1
        a['pwm_sol_pct']=a['pwm_sag_pct']=np.minimum(np.arange(len(g))//8,g.pwm_sol_pct.iloc[0])
        a.to_csv(f/f'RUN{i:04}.TXT',sep='\t',index=False)
    convert(f,f/'new.tsv')
    d=pd.read_csv(f/'new.tsv',sep='\t')
    assert d.groupby('run_id').pwm_applied_sol_pct.first().eq(0).all()
    assert d.groupby('run_id').pwm_sol_pct.nunique().eq(1).all()
    try: convert(f,f/'new.tsv')
    except FileExistsError: pass
    else: raise AssertionError('Existing file not protected')
    print('Import and ramp preservation OK')
