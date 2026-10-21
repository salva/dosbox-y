#!/usr/bin/env python3
import os, subprocess
from pathlib import Path
root=Path(__file__).resolve().parents[2]
work=Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/'machine-service'
work.mkdir(exist_ok=True)
subprocess.run(['g++','-std=gnu++14','-Wall','-Wextra','-Werror',str(root/'tests/machine-service/check.cpp'),'-o',str(work/'check')],check=True)
subprocess.run([str(work/'check')],check=True)
s=(root/'src/dosbox.cpp').read_text()
assert 'MachineService::Coordinator::Scope machine_owner(machine_service,kind' in s
assert 'ret=(*loop)();' in s
assert 'if (!ret) machine_service.service(machine_service_slice,machine_service_context);' in s
assert s.index('ret=(*loop)();', s.index('void DOSBOX_RunMachine(MachineService::Kind kind)')) < s.index('if (!ret) machine_service.service')
print('machine loop service location/nonzero-result preservation PASS (source)')

callback=(root/'src/cpu/callback.cpp').read_text()
shell=(root/'src/shell/shell_misc.cpp').read_text()
assert shell.count('CALLBACK_RunShellExec();')==1
assert 'SETFLAGBIT(IF,false);\n\t\tCALLBACK_RunShellExec();' in shell
assert 'CALLBACK_RunRealIntOwned(intnum,MachineService::Kind::Unclassified);' in callback
assert 'CALLBACK_RunRealIntOwned(0x21,MachineService::Kind::ShellExecGuest);' in callback
assert 'assert(reg_ax==0x4b00);' in callback
assert (root/'src/gui/sdlmain.cpp').read_text().count('DOSBOX_RunMachine(MachineService::Kind::RootGuest);')==1
print('narrow shell EXEC/top launch classification PASS (source)')
