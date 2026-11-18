"""Own the installed bridge child, making normal EOF/reap observable.

Unlike the SDK stdio context manager, forced termination is not a normal
return. The caller must have verified the descriptor before invoking this.
"""
import subprocess
from pathlib import Path

import anyio
from anyio.streams.buffered import BufferedByteReceiveStream
from mcp import ClientSession, types
from mcp.shared.message import SessionMessage


async def run_installed_bridge(descriptor, descriptor_path, operation, errlog, *, installed_launcher=False, observe=None):
    paths = descriptor['paths']
    if installed_launcher:
        launcher = str(Path(paths['python']).with_name('bridge-mcp-ghidra'))
        command = [launcher, '--project', 'combined']
    else:
        command = [paths['python'], '-B', paths['bridge'], '--descriptor', str(descriptor_path)]
    if any(not Path(p).is_absolute() for p in (command[0], paths['project'])):
        raise ValueError('installed bridge requires absolute descriptor paths')
    process = await anyio.open_process(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                       stderr=errlog, cwd=paths['project'], env=descriptor['environment'])
    incoming, reads = anyio.create_memory_object_stream(0)
    writes, outgoing = anyio.create_memory_object_stream(0)
    writer_done = anyio.Event()
    reader_done = anyio.Event()

    async def receive():
        stream = BufferedByteReceiveStream(process.stdout)
        async with incoming:
            while True:
                try:
                    line = await stream.receive_until(b'\n', 8 * 1024 * 1024)
                except anyio.IncompleteRead:
                    # SDK framing requires a trailing newline; a partial record
                    # is not a normal EOF (including after the last call).
                    if stream.buffer:
                        raise ValueError('bridge closed on a partial JSON-RPC frame')
                    break
                await incoming.send(SessionMessage(types.JSONRPCMessage.model_validate_json(line)))
        reader_done.set()

    async def send():
        async with outgoing:
            async for item in outgoing:
                await process.stdin.send(item.message.model_dump_json(by_alias=True, exclude_none=True).encode() + b'\n')
        writer_done.set()

    try:
        with anyio.fail_after(180):
            async with anyio.create_task_group() as tasks:
                tasks.start_soon(receive)
                tasks.start_soon(send)
                async with ClientSession(reads, writes) as session:
                    if observe is not None:
                        value = await operation(session, lambda: observe(process.pid, command))
                    else:
                        value = await operation(session)
                await writes.aclose()
                # Wait for the writer before sending EOF; do not race a final frame.
                # Session exit closes its write stream, so the writer exits its loop.
                with anyio.fail_after(5):
                    await writer_done.wait()
                    await process.stdin.aclose()
                    code = await process.wait()
                    await reader_done.wait()
                if type(code) is not int or code != 0:
                    raise RuntimeError(f'installed bridge pid={process.pid} wait={code}')
    finally:
        with anyio.CancelScope(shield=True):
            if process.returncode is None:
                try:
                    process.kill()
                except ProcessLookupError:
                    pass
                await process.wait()
            await process.aclose()
    return value, {'pid': process.pid, 'wait': code, 'stdin_eof': True, 'stdout_eof': True}
