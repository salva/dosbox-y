"""Allowlist the successor's terminal projection, never certify native NORMAL."""
import json
import re
import sys
import tarfile

from pathlib import Path

sys.path.append(str(Path(__file__).parent))
from inert_stopped_receipt import read_receipt

NAME = 'TERMINAL_PROJECTION.json'
CLOSURE = ['TOOL', 'PROJECT', 'MCP', 'FRONTEND']


def validate(stream, guest, plan):
    def require(ok):
        if not ok:
            raise ValueError('terminal projection mismatch; no replay')

    def positive(value):
        return type(value) is int and value > 0

    def owner(value):
        require(type(value) is dict and set(value) == {'pid', 'start_ticks'} and
                all(positive(v) for v in value.values()))
        return value['pid']

    require(all(re.fullmatch('[a-f0-9]{64}', v) for v in (guest, plan)))
    body = read_receipt(stream, NAME)
    value = json.loads(body)
    require(type(value) is dict and set(value) == {'guest', 'plan_sha256', 'supervisor', 'facts'})
    require((value['guest'], value['plan_sha256']) == (guest, plan))
    facts = value['facts']
    require(type(facts) is dict and set(facts) == {'jvm', 'x', 'bridge', 'teardown', 'closure', 'wait_boundary'})
    require(facts['closure'] == CLOSURE and facts['wait_boundary'] == 'NOT_INDEPENDENTLY_OBSERVED')
    pids = [owner(value['supervisor']), *(owner(facts[k]) for k in ('jvm', 'x', 'bridge'))]
    teardown = facts['teardown']
    require(type(teardown) is dict and set(teardown) == {'lua_pid', 'lua_start', 'dosbox_pid', 'dosbox_start',
                                                        'fd3_inodes', 'rmi_inodes'})
    for role in ('lua', 'dosbox'):
        require(positive(teardown[role+'_pid']) and positive(teardown[role+'_start']))
        pids.append(teardown[role+'_pid'])
    require(pids[0] == 1 and len(set(pids)) == len(pids))
    inodes = []
    for channel in ('fd3_inodes', 'rmi_inodes'):
        pair = teardown[channel]
        require(type(pair) is list and len(pair) == 2 and all(positive(v) for v in pair))
        inodes.extend(pair)
    require(len(set(inodes)) == len(inodes))
    require(body == (json.dumps(value, sort_keys=True, separators=(',', ':'))+'\n').encode())
    return body


if __name__ == '__main__':
    try:
        sys.stdout.buffer.write(validate(sys.stdin.buffer, *sys.argv[1:]))
    except (ValueError, tarfile.TarError) as exc:
        sys.exit(str(exc))
