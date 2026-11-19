"""Generate the marker-only supervisor from the reviewed zero-native base; never run it."""
import argparse
import hashlib
from pathlib import Path

BASE = '1a62922b6d438d3875e8cc9a5030a81b9a2e7467012b6c9e2f476dd53c4ae2fe'


def materialize(raw):
    if hashlib.sha256(raw).hexdigest() != BASE:
        raise ValueError('unexpected supervisor base')
    text = raw.decode()
    start = text.index('async def qualify(')
    end = text.index('def main():', start)
    text = text[:start] + 'from owned_marker_sdk import qualify_marker\n\n\n' + text[end:]
    for old, new in (
        ('zero-native-reviewed-descriptor.json', 'marker-reviewed-descriptor.json'),
        ('ZERO_NATIVE_MODE', 'OWNED_MARKER_MODE'),
        ("'CombinedInstalledWitness'", "'OwnedMarkerScenario'"),
        ('asyncio.run(qualify(d, descriptor, j, gates))',
         'asyncio.run(qualify_marker(d, descriptor, j, gates, run_installed_bridge,\n'
         '                                           observe_installed, exact_live_catalog))'),
        ("if not (gates/'after.go').exists():\n                    (gates/'scenario.abort').touch(exist_ok=False)",
         "if not (gates/'marker_client_closed.go').exists():\n                    (gates/'scenario.abort').touch(exist_ok=True)"),
    ):
        if text.count(old) != 1:
            raise ValueError('unexpected generation seam: ' + old)
        text = text.replace(old, new)
    return text.encode()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    with args.output.open('xb') as out:
        out.write(materialize(args.base.read_bytes()))
