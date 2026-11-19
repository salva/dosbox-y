"""Read a bounded docker-cp tar stream without extracting archive paths."""
import io
import json
import re
import sys
import tarfile


def read_receipt(stream, filename):
    data = stream.read(16385)
    if not data or len(data) > 16384:
        raise ValueError('missing or oversized receipt archive')
    with tarfile.open(fileobj=io.BytesIO(data), mode='r:') as archive:
        member = archive.next()
        if (member is None or member.name != filename or member.offset != 0 or
                member.offset_data != 512 or member.type != tarfile.REGTYPE or
                member.pax_headers or not 0 < member.size <= 2048):
            raise ValueError('expected a bounded regular receipt.json')
        body = archive.extractfile(member).read()
        end = archive.offset
        if archive.next() is not None or len(data) < end + 1024 or any(data[end:]):
            raise ValueError('unexpected archive trailer')
    return body


def validate(stream, allocation, nested='no'):
    if not re.fullmatch('[a-f0-9]{64}', allocation):
        raise ValueError('invalid allocation ID')
    body = read_receipt(stream, 'receipt.json')
    expected = {'allocation': allocation, 'kind': 'INERT_FIXTURE', 'child_wait': 0}
    if nested == 'yes':
        expected.update(kind='INERT_NESTED_CHANNELS',
                        checks=['stable', 'duplicate_refused', 'transient_not_excluded', 'replacement_refused'],
                        waits=['inner', 'middle', 'outer'])
    elif nested != 'no':
        raise ValueError('unknown inert receipt kind')
    wire = json.dumps(expected, sort_keys=True, separators=(',', ':')).encode() + b'\n'
    if body != wire:
        raise ValueError('semantic receipt mismatch; no replay')
    return wire


if __name__ == '__main__':
    try:
        sys.stdout.buffer.write(validate(sys.stdin.buffer, *sys.argv[1:]))
    except (ValueError, tarfile.TarError) as exc:
        sys.exit(str(exc))
