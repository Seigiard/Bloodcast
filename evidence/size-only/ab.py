import os, sys, json, subprocess as sp, platform
from pathlib import Path
from statistics import median

def run(*args, cwd=None):
    sp.run(args, cwd=cwd, check=True, stdout=sys.stderr)

data = dict(os=platform.mac_ver()[0], cpu=sp.check_output(['sysctl','-n','machdep.cpu.brand_string'],text=True).strip(), sizes={}, pairs=[])
names = ['base','opt']
os.environ['BLOODCAST_SIGN_ID']='-'
for instrument in [False, True]:
    for name in names:
        tree=Path(name+('-bench' if instrument else ''))
        tree.mkdir()
        run('tar','-xf',name+'.tar','-C',tree)
        if instrument:
            run(sys.executable,'workload.py',tree)
        run('./scripts/make-app.sh',cwd=tree)
        app=tree/'dist/Bloodcast.app'
        if not instrument:
            data['sizes'][name]=dict(app=sum(f.stat().st_size for f in app.rglob('*') if f.is_file() and not f.is_symlink()),exe=(app/'Contents/MacOS/bloodcast').stat().st_size)
            print(data['sizes'],file=sys.stderr,flush=True)
for i in range(17):
    pair={}
    for name in (names if i%2 else names[::-1]):
        home=Path(f'home-{i}-{name}').absolute()
        home.mkdir()
        env=dict(os.environ, HOME=str(home),BLOODCAST_VERIFY_DIR=str(home), BC_PROFILE='upstream')
        pair[name]=json.loads(sp.check_output([sys.executable,'measure.py',name+'-bench/dist/Bloodcast.app/Contents/MacOS/bloodcast'],env=env))
        print(i,name,pair[name]['launch_ms'],file=sys.stderr,flush=True)
    if i:
        data['pairs'].append(pair)
data['medians']={n:{k:median(p[n][k] for p in data['pairs']) for k,v in pair[n].items() if isinstance(v,(int,float))} for n in names}
print(json.dumps(data,indent=2))
