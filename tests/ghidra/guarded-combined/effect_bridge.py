"""Own the one installed console, with bounded EOF and containment paths.

Framing follows the retained qualifier_process.py, but this path has no
alternate launcher and never uses a process context manager's implicit wait.
"""
import subprocess

import anyio
from anyio.streams.buffered import BufferedByteReceiveStream
from mcp import ClientSession, types
from mcp.shared.message import SessionMessage


async def contain(process):
    with anyio.CancelScope(shield=True):
        try:
            if process.returncode is None:
                process.kill()
        except ProcessLookupError:
            pass
        finally:
            try:
                with anyio.fail_after(10):
                    await process.wait()
            except TimeoutError as error:
                raise RuntimeError(f'bridge pid={process.pid} reap UNKNOWN; no replay') from error
        # The pinned asyncio backend's aclose() can shield a second wait.
        # Enter it only after its exit event has been confirmed.
        with anyio.fail_after(5):
            await process.aclose()


async def run_installed_bridge(descriptor, descriptor_path, operation, errlog, *, installed_launcher=False, observe=None):
    if not installed_launcher or observe is None:
        raise ValueError('combined requires observed installed console')
    spec = descriptor['commands']['bridge']
    command = spec['argv']
    process = await anyio.open_process(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                      stderr=errlog, cwd=spec['cwd'], env=spec['env'])
    try:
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
                        if stream.buffer:
                            raise ValueError('partial bridge JSON-RPC frame')
                        break
                    await incoming.send(SessionMessage(types.JSONRPCMessage.model_validate_json(line)))
            reader_done.set()

        async def send():
            async with outgoing:
                async for item in outgoing:
                    await process.stdin.send(item.message.model_dump_json(by_alias=True, exclude_none=True).encode() + b'\n')
            writer_done.set()

        with anyio.fail_after(180):
            async with anyio.create_task_group() as tasks:
                tasks.start_soon(receive)
                tasks.start_soon(send)
                async with ClientSession(reads, writes) as session:
                    value = await operation(session, lambda: observe(process.pid, command))
                await writes.aclose()
                with anyio.fail_after(5):
                    await writer_done.wait()
                    await process.stdin.aclose()
                    code = await process.wait()
                    await reader_done.wait()
                if type(code) is not int or code != 0:
                    raise RuntimeError(f'installed bridge pid={process.pid} wait={code}')
    finally:
        # An outer allocation deadline must still contain the whole process tree.
        await contain(process)
    return value, {'pid': process.pid, 'wait': code, 'stdin_eof': True, 'stdout_eof': True}
