"""Run only with the shared game slot and Data path claims. Never attach to a live session."""
from pathlib import Path
import os,sys,zipfile,time,json,hashlib,psutil
d=Path(__file__).resolve().parent
root=d.parents[2]
w=root/'Build/ElinTraversal'
data=root/'Data'
sys.path.insert(0,str(root/'SFCoreFixes/tools/modbot'))
from check_motion import check
def digest(b):return hashlib.sha256(b).hexdigest()
def replace(path,b):
    temporary=path.with_name(path.name+'.elin-probe-tmp')
    with temporary.open('xb') as f:f.write(b)
    temporary.replace(path)
def main():
    if '--run' not in sys.argv:raise SystemExit('Explicit --run required after claiming the game and Data files.')
    if not os.getenv('AGENT_HUB_AGENT'):raise SystemExit('Identify the agent holding the game slot.')
    directory=w/'runs'/time.strftime('%Y%m%d-%H%M%S')
    channel=directory/'channel'
    os.environ['MODBOT_CHANNEL']=str(channel)
    import modbot as bot
    # tasklist is not available to every Windows client.
    def pids(name):
        return [p.pid for p in psutil.process_iter(['name']) if (p.info['name'] or '').casefold()==name.casefold()]
    bot.game_pids=lambda:pids('Starfield.exe')
    bot._mo2_pids=lambda:pids('ModOrganizer.exe')
    bot.check_game_slot('ElinTraversal fresh pose test')
    if bot.game_pids() or not bot.MO2_EXE or not bot.MO2_EXE.exists():raise SystemExit('Game busy or MO2 unavailable')
    if os.environ.get('MODBOT_MO2_PROFILE'):raise SystemExit('No profile switch for this test')
    bot.RUNS=directory
    channel.mkdir(parents=True)
    backup=directory/'previous'
    backup.mkdir()
    ini=data/'SFSE/Plugins/ModBot.ini'
    raw=ini.read_bytes()
    assert raw.count(b'sChannelDir=')==1
    assert not raw.split(b'sChannelDir=')[1].splitlines()[0].strip()
    with zipfile.ZipFile(w/('Pact/ElinTraversal-Update.zip' if '--pact' in sys.argv else 'ElinTraversal-Update.zip')) as z:
        assert set(z.namelist())=={'ElinSummons.esm','ElinSummons - Main.ba2','ElinSummons - Textures.ba2'}
        updates={data/k:z.read(k) for k in z.namelist()}
    updates[ini]=raw.replace(b'sChannelDir=',b'sChannelDir='+str(channel).encode('ascii'))
    before={p:p.read_bytes() for p in updates}
    for p,b in before.items():(backup/p.name).write_bytes(b)
    (backup/'files.json').write_text(json.dumps({str(p):[digest(before[p]),digest(b)] for p,b in updates.items()},indent=2))
    changed=[]
    own_pid=None
    try:
        for p,b in updates.items():
            if before[p]==b:continue
            if p.read_bytes()!=before[p] or bot.game_pids():raise RuntimeError('Files or game changed before launch')
            replace(p,b)
            changed.append(p)
        assert all(p.read_bytes()==v for p,v in updates.items())
        print('Staged temporary files',directory,flush=True)
        own_pid=bot.launch(False,210)["pid"]
        code,result=bot.run_one(json.loads((d/('pact_probe.json' if '--pact' in sys.argv else 'motion_probe.json')).read_text()),'motion_probe',540)
        if not result:raise RuntimeError('No ModBot result')
        (directory/'sample.json').write_text(json.dumps(result))
        failures=check(result)
        (directory/'findings.json').write_text(json.dumps(failures,indent=1))
        print('ModBot code',code,'failures',len(failures),failures[:8])
        if failures or code:raise SystemExit(1)
    finally:
        if own_pid and own_pid in bot.game_pids() and (bot.bot_alive() or {}).get("pid")==own_pid:
            try:bot.run_one({'name':'quit','steps':[{'do':'quit'}]},'quit',30,quiet=True)
            except Exception as exc:print('Test shutdown failed',exc)
        for i in range(60):
            if not changed or not bot.game_pids():break
            time.sleep(1)
        if changed and bot.game_pids():raise RuntimeError(f'Game still open. Backup retained in {backup}')
        for p in reversed(changed):
            if p.read_bytes()==updates[p]:
                replace(p,before[p])
            elif p.read_bytes()!=before[p]:
                print('External edit retained',p)
        assert all(p.read_bytes()==b for p,b in before.items()),backup
        print('Original installation verified')
if __name__=='__main__':main()

