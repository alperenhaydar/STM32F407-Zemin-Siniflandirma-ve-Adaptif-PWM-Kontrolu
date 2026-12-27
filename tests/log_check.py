import subprocess as sp, tempfile, csv
from pathlib import Path
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as tmp:
    f=Path(tmp)
    exe=f/'logger.exe'
    sp.run(['gcc','-std=c11','-Wall','-Wextra','-Werror','-Itests/stubs','-Ifirmware/Core/Inc',
            'tests/logger.c','firmware/Core/Src/speed_calibration.c','-lm','-o',str(exe)],check=True,cwd=root)
    sp.run([exe],cwd=f,check=True)
    with (f/'RUN0001.TXT').open() as file:
        rows=list(csv.DictReader(file,delimiter='\t'))
    assert len(rows)==3200 and (f/'RUN0002.TXT').exists()
    assert all(int(r['ornek_no'])==i and r['run_id']=='RUN0001' and r['ax_raw_int8']=='-128'
               and r['pwm_sol_pct']==r['pwm_sag_pct']=='75' for i,r in enumerate(rows,1))
    print('Host log serialization, unique filenames, short write and wheel estimate OK')
with tempfile.TemporaryDirectory() as tmp:
    card=Path(tmp)/'card.exe'
    sp.run(['gcc','-std=c11','-Wall','-Wextra','-Werror','-Wno-unused-function','-Itests/stubs','tests/card.c','-o',str(card)],check=True,cwd=root)
    sp.run([card],check=True)
