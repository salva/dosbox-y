"""Bounded, nonsecret terminal projection. Guest evidence, not host containment."""
import effect_contract as c

CLOSURE = {
    'TOOL': 'retained debugger frame/membership/channels closed',
    'PROJECT': 'retained project closed; manager/workspaces empty',
    'MCP': 'retained worker executor terminated; retained transport threads joined; UDS channel closed/socket absent',
    'FRONTEND': 'retained frontend frame disposed; membership/project/channels closed; scenarioCode=0',
}


def terminal(gates, jvm, x, native, console):
    def load(name, cap=4096):
        # The Java/Python SDK receipts need not use canonical key ordering.
        return c.json.loads(c.read(gates/name, cap), object_pairs_hook=c.unique)

    for stage, expected in CLOSURE.items():
        c.require(c.read(gates/(stage+'_CLOSED_NORMAL.receipt'), 512) == expected.encode(),
                  'wrong ordered closure '+stage)
    for name, owner in (('JVM', jvm), ('X', x)):
        c.require(load(name+'_WAIT.json') == {'pid':owner['pid'], 'wait':0}, 'wrong '+name+' wait')
    before = load('ACTIVE_CLIENT.json', 8192)['value']
    reap = load('ACTIVE_CLIENT_REAP_CONSUMED.json')['value']
    c.require(before == dict(console, nonce=before['nonce']) and
              c.re.fullmatch('[0-9a-f]{32}', before['nonce']) and
              reap == {'nonce':before['nonce'], 'pid':console['pid'], 'start_ticks':console['start_ticks'],
                       'wait':0, 'stdin_eof':True, 'stdout_eof':True}, 'wrong consumed bridge reap')
    absence = load('NATIVE_CHANNELS_ABSENT.json')
    for label in ('lua', 'dosbox'):
        c.require((absence[label+'_pid'], absence[label+'_start']) ==
                  (native[label]['pid'], native[label]['start_ticks']), 'wrong teardown owner')
    for what in ('fd3','rmi'):
        c.require(absence[what+'_inodes'] == native[what+'_pair']['inodes'], 'wrong teardown channel')
    def identity(owner):
        return {k:owner[k] for k in ('pid','start_ticks')}
    return dict(jvm=identity(jvm), x=identity(x), bridge=identity(console), teardown=absence,
                closure=list(CLOSURE), wait_boundary='NOT_INDEPENDENTLY_OBSERVED')
