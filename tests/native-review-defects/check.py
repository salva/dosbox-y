"""KD-D01/D02 regression; deterministic composed doubles, not emulator faults."""
import os, subprocess, shlex, tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[2]
work=Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/'review-defects-red';work.mkdir(exist_ok=True)
flags=shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','libpng'],text=True))
subprocess.run(['g++','-std=gnu++14','-Wall','-Wextra','-Werror','-I'+str(root/'include'),str(root/'tests/native-review-defects/exhaustion.cpp'),'-o',str(work/'exhaustion'),*flags],check=True)
with tempfile.TemporaryDirectory(dir=work) as directory:
    result=subprocess.run([str(work/'exhaustion'),directory])
    print('KD-D01 composed max renderer counter check exit',result.returncode,flush=True)
endpoint=(root/'src/hardware/live_tasks.h').read_text()
publisher=(root/'src/hardware/capture_publish.h').read_text()
assert 'result.quarantined=fileio.unlink(root,name,0)!=0' in publisher
quarantine_consumed='publication.quarantined' in endpoint
print('KD-D02 publisher has failed-unlink quarantine; Endpoint consumes outcome:',quarantine_consumed,flush=True)
assert result.returncode==0 and quarantine_consumed, 'KD-D01/D02 owning composition gaps remain'

sdl=(root/"src/gui/sdlmain.cpp").read_text()
assert "c.frame_exhausted=RENDER_CompletedFrameExhausted()" in sdl
