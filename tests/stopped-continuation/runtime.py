import os,subprocess,pathlib
root=pathlib.Path(__file__).resolve().parents[2]
w=pathlib.Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/('stopped-continuation-'+os.environ.get('F01_METHOD','step'))
w.mkdir(exist_ok=True)
(w/'fixture.conf').write_text('[sdl]\noutput=surface\n[cpu]\ncore=normal\ncycles=fixed 3000\n[mixer]\nnosound=true\n')
r,wr=os.pipe();xlog=open(w/'x.log','wb');x=subprocess.Popen(['Xvfb','-displayfd',str(wr),'-screen','0','800x600x24'],pass_fds=(wr,),stdout=xlog,stderr=xlog);os.close(wr)
p=None
try:
 with os.fdopen(r) as display_pipe: d=display_pipe.readline().strip()
 assert d and x.poll() is None, 'private Xvfb failed before display readiness'
 with open(w/'emulator.log','wb') as log:
  p=subprocess.Popen([str(root/'src/dosbox-x'),'-conf',str(w/'fixture.conf'),'-noconsole','-debug-lua-script',str(root/'tests/stopped-continuation/check.lua'),'-debug-lua-validation-exit'],cwd=root,env=dict(os.environ,DISPLAY=':'+d,SDL_AUDIODRIVER='dummy'),stdout=log,stderr=log)
  try: print('EMULATOR_EXIT',p.wait(timeout=20))
  except subprocess.TimeoutExpired:p.kill();print('DEADLINE_KILLED',p.wait())
finally:
 if p is not None and p.poll() is None:p.kill();p.wait()
 x.terminate()
 try:x.wait(timeout=2)
 except subprocess.TimeoutExpired:x.kill();x.wait()
 print('OWNED_CLEANUP',None if p is None else p.returncode,x.returncode)
text=(w/'emulator.log').read_text(errors='replace')
print(text)
assert p.returncode==0 and 'ERROR_AND_CONTINUATION_DENIAL_PASS' in text
