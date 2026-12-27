"""Run-level comparisons. Run train_svm.py before this script."""
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from sklearn.metrics import confusion_matrix
from train_svm import *
O=ROOT/'results'
O.mkdir(exist_ok=True)
D=pd.read_csv(DATA,sep='\t')
# Compute from the selected input, never reuse stale feature exports.
A=pd.DataFrame([[name,label,pwm,start,*extract_features(raw*.072)]
                for name,label,pwm,start,raw in windows(DATA)],
               columns=['run_id','label','pwm_pct','start_index',*FEAT_NAMES])
labels=['Parke','Kum','Çakıl']
X=A[FEAT_NAMES].values
Y=np.array([LABELS.index(v) for v in A.label])
groups=A.run_id.values
def threshold(x,y,z):
    u=np.unique(x)
    t=(u[1:]+u[:-1])/2
    below=x[:,None]<t
    s=np.array([below[y==i].sum(axis=0) for i in range(3)])
    correct=(s[0]-s[1])[:,None]+s[1]-s[2]+sum(y==2)
    i,j=np.unravel_index(np.triu(correct,1).argmax(),correct.shape)
    return np.digitize(z,[t[i],t[j]]),t[i],t[j]
methods={'SVM':list(range(7)),'RMS':[0],'RMS_K':[0,1],
         'no_RMS':list(range(1,7)),'no_K':[0,2,3,4,5,6],'no_bands':[0,1,5,6],
         'no_ratio':[0,1,2,3,4,6],'no_flat':list(range(6))}
parts=[]
for name in sorted(set(groups[Y!=2])):
    mask=groups==name
    b=A.loc[mask,['run_id','start_index','pwm_pct']].copy()
    b['true']=Y[mask]
    b['threshold'],b['low'],b['high']=threshold(X[~mask,0],Y[~mask],X[mask,0])
    for key,cols in methods.items():
        m=make_pipeline(StandardScaler(),LinearSVC(C=1,dual=False,random_state=42,max_iter=30000))
        m.fit(X[~mask][:,cols],Y[~mask])
        b[key]=m.predict(X[mask][:,cols])
    parts.append(b)
B=pd.concat(parts)
B.to_csv(O/'fold_predictions.csv',index=False)
assert len(B)==300 and B.run_id.nunique()==20
pd.DataFrame({'code':range(3),'surface':LABELS}).to_csv(O/'evaluation_labels.csv',index=False)
stats=[]
for key in ["threshold",*methods]:
    hit=B[key].eq(B.true)
    r=hit.groupby(B.run_id).mean()
    stats.append([key,hit.sum(),100*r.mean(),100*r.std(),100*r.min(),100*r.max()])
    if key in ['threshold','SVM']:
        m=confusion_matrix(B.true,B[key],labels=range(3))[:2]
        print(key,m)
        fig,ax=plt.subplots(figsize=(5.5,2.45))
        ax.imshow(m,vmin=0,vmax=150,cmap='Blues',aspect='auto')
        ax.set(xticks=range(3),yticks=range(2),xticklabels=labels,yticklabels=labels[:2],
               xlabel='Tahmin',ylabel='Kayıt etiketi')
        for y,x in np.ndindex(m.shape):
            ax.text(x,y,str(m[y,x]),ha='center',va='center',color='white' if m[y,x]>75 else 'black',fontsize=14)
        fig.tight_layout()
        fig.savefig(O/(key+'.png'),dpi=220);plt.close()
T=pd.DataFrame(stats,columns=['method','correct','mean_pct','sd_pp','min_pct','max_pct'])
print(T.to_string(index=False));T.to_csv(O/'ablation.csv',index=False)
R=B[['threshold','SVM']].eq(B.true,axis=0).groupby([B.run_id,B.pwm_pct]).sum()
print(R.groupby('pwm_pct').sum(),R.groupby('pwm_pct').size())
R.to_csv(O/'by_run.csv')
print(pd.crosstab(B.threshold==B.true,B.SVM==B.true))
fig,axes=plt.subplots(1,3,figsize=(10,3),sharey=True)
for ax,s,l in zip(axes,LABELS,labels):
    name=sorted(D.loc[(D.zemin_gercek==s)&(D.pwm_sol_pct==30),'run_id'].unique())[0]
    z=D.loc[D.run_id==name,'az_g'].values
    z=z-z.mean()
    print(name,z.min(),z.max(),z.argmax())
    ax.plot(np.arange(len(z))/400,z,linewidth=.65)
    ax.set(title=l+'  (%30 PWM)',xlabel='Süre (s)',xlim=(0,8),ylim=(-1.12,1.12))
    ax.grid(alpha=.25)
axes[0].set_ylabel('Merkezlenmiş Z ivmesi (g)')
fig.tight_layout();fig.savefig(O/'traces.png',dpi=230);plt.close()
print(A.groupby(['label','pwm_pct']).rms_g.mean())
runs=D.groupby('run_id',sort=False).agg(surface=('zemin_gercek','first'),pwm_pct=('pwm_sol_pct','first'),samples=('ornek_no','size'))
runs['windows']=A.groupby('run_id').size()
runs['mean_window_rms_g']=A.groupby('run_id').rms_g.mean()
runs.to_csv(O/'run_inventory.csv')
A.groupby(['label','pwm_pct']).agg(runs=('run_id','nunique'),windows=('run_id','size'),mean_window_rms_g=('rms_g','mean')).to_csv(O/'surface_pwm.csv')
P=R.groupby('pwm_pct').sum().rename(columns={'threshold':'threshold_correct','SVM':'svm_correct'})
P['windows']=B.groupby('pwm_pct').size()
for k in ['threshold','svm']:
    P[k+'_errors']=P.windows-P[k+'_correct']
P.to_csv(O/'by_pwm.csv')
fig,ax=plt.subplots(figsize=(8,3.5))
for x,k,label,color in [(-.17,'threshold','RMS eşikleri','#305575'),(.17,'svm','Doğrusal SVM','#208477')]:
    b=ax.bar(np.arange(len(P))+x,P[k+'_errors'],.34,label=label,color=color)
    ax.bar_label(b,padding=3)
ax.set(xticks=range(len(P)),xticklabels=[f'%{i} PWM' for i in P.index],ylabel='Hatalı karar sayısı',ylim=(0,1.2*max(1,P.threshold_errors.max(),P.svm_errors.max())))
ax.set_axisbelow(True);ax.grid(axis='y',alpha=.2);ax.legend(frameon=False)
fig.tight_layout();fig.savefig(O/'pwm_errors.png',dpi=220);plt.close()
