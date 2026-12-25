"""Starts cunductor-mcp.exe as an MCP client and as a user do, and shows no window.

    python -I start_ways.py <cunductor-mcp.exe>

Never start it here with a console of its own: the default terminal opens on the user's desktop, also from another window station.
So a client starts it with CREATE_NO_WINDOW, and by hand it runs in a pseudo console. That no window comes up without that flag is
the manifest's work, which is looked up in the file. Exit 0 = all as it should be.
"""
import ctypes as C
import ctypes.wintypes as W
import json
import subprocess
import sys
import time

kernel = C.WinDLL("kernel32", use_last_error=True)
PING = b'{"jsonrpc":"2.0","id":1,"method":"ping"}\n'
PONG = {"jsonrpc": "2.0", "id": 1, "result": {}}


class StartupInfo(C.Structure):
    _fields_ = [("cb", W.DWORD), ("reserved", W.LPWSTR), ("desktop", W.LPWSTR), ("title", W.LPWSTR), ("place", W.DWORD * 7), ("flags", W.DWORD),
                ("show", W.WORD), ("cb2", W.WORD), ("reserved2", C.c_void_p), ("stdin", W.HANDLE), ("stdout", W.HANDLE), ("stderr", W.HANDLE),
                ("attributes", C.c_void_p)]


class ProcessInfo(C.Structure):
    _fields_ = [("process", W.HANDLE), ("thread", W.HANDLE), ("pid", W.DWORD), ("tid", W.DWORD)]


kernel.CreatePseudoConsole.argtypes = [W.DWORD, W.HANDLE, W.HANDLE, W.DWORD, C.c_void_p]
kernel.CreatePseudoConsole.restype = C.c_long
kernel.ClosePseudoConsole.argtypes = [C.c_void_p]
kernel.UpdateProcThreadAttribute.argtypes = [C.c_void_p, W.DWORD, C.c_size_t, C.c_void_p, C.c_size_t, C.c_void_p, C.c_void_p]
kernel.LoadLibraryExW.restype = kernel.FindResourceW.restype = kernel.LoadResource.restype = kernel.LockResource.restype = C.c_void_p
kernel.LoadLibraryExW.argtypes = [W.LPCWSTR, W.HANDLE, W.DWORD]
kernel.FindResourceW.argtypes = [C.c_void_p] * 3
kernel.LoadResource.argtypes = kernel.SizeofResource.argtypes = [C.c_void_p] * 2
kernel.LockResource.argtypes = [C.c_void_p]


def must(ok):
    if not ok:
        raise C.WinError(C.get_last_error())
    return ok


class PseudoConsole:
    """A program in a console without a window."""

    def __init__(self, command):
        theirs_in, self.keys, self.out, theirs_out = W.HANDLE(), W.HANDLE(), W.HANDLE(), W.HANDLE()
        must(kernel.CreatePipe(C.byref(theirs_in), C.byref(self.keys), None, 0))
        must(kernel.CreatePipe(C.byref(self.out), C.byref(theirs_out), None, 0))
        self.console, self.text = C.c_void_p(), b""
        if kernel.CreatePseudoConsole(30 << 16 | 120, theirs_in, theirs_out, 0, C.byref(self.console)):
            raise OSError("no pseudo console")
        kernel.CloseHandle(theirs_in)
        kernel.CloseHandle(theirs_out)
        size = C.c_size_t()
        kernel.InitializeProcThreadAttributeList(None, 1, 0, C.byref(size))
        self.list = C.create_string_buffer(size.value)
        must(kernel.InitializeProcThreadAttributeList(self.list, 1, 0, C.byref(size)))
        must(kernel.UpdateProcThreadAttribute(self.list, 0, 0x20016, self.console, C.sizeof(C.c_void_p), None, None))
        info, self.of = StartupInfo(), ProcessInfo()
        # No handles, or it would get those of this script instead of the console's.
        info.cb, info.flags, info.attributes = C.sizeof(info), 0x100, C.addressof(self.list)
        must(kernel.CreateProcessW(None, C.create_unicode_buffer(command), None, None, False, 0x80000, None, None, C.byref(info), C.byref(self.of)))

    def shows(self, what, seconds=20):
        end, n = time.time() + seconds, W.DWORD()
        while what not in self.text and time.time() < end:
            if kernel.PeekNamedPipe(self.out, None, 0, None, C.byref(n), None) and n.value:
                b = C.create_string_buffer(n.value)
                kernel.ReadFile(self.out, b, n.value, C.byref(n), None)
                self.text += b.raw[:n.value]
            else:
                time.sleep(0.02)
        return what in self.text

    def type(self, keys):
        must(kernel.WriteFile(self.keys, keys, len(keys), C.byref(W.DWORD()), None))

    def ended(self, seconds):
        return kernel.WaitForSingleObject(self.of.process, int(seconds * 1000)) == 0

    def close(self):
        if not self.ended(0):
            kernel.TerminateProcess(self.of.process, 99)
        kernel.CloseHandle(self.out)
        kernel.CloseHandle(self.keys)
        kernel.ClosePseudoConsole(self.console)


def manifest(exe):
    module = must(kernel.LoadLibraryExW(exe, None, 2))          # as data
    found = kernel.FindResourceW(module, 1, 24)
    return C.string_at(kernel.LockResource(kernel.LoadResource(module, found)), kernel.SizeofResource(module, found)) if found else b""


failed = 0


def check(way, ok, seen):
    global failed
    failed += not ok
    if not ok or "-v" in sys.argv:
        print(("ok     " if ok else "FAILED ") + way + ": " + str(seen))


def main():
    exe = sys.argv[1]
    detached = b">detached</consoleAllocationPolicy>" in manifest(exe)
    check("the manifest", detached, "no console unless there is one")
    for way, command in (("a client", f'"{exe}"'), ("a client through cmd /c", f'cmd.exe /d /s /c ""{exe}""')):
        r = subprocess.run(command, input=PING, capture_output=True, timeout=30, creationflags=subprocess.CREATE_NO_WINDOW)
        check(way, json.loads(r.stdout or b"null") == PONG and not r.stderr and r.returncode == 0, r)

    p = PseudoConsole(f'"{exe}"')
    try:
        told, stays = p.shows(b"MCP"), not p.ended(1)
        p.type(b" ")
        check("by hand, alone in its console", told and stays and p.ended(10), (p.text, "stays", stays))
    finally:
        p.close()
    # The shell stays, so it does not wait: a key it waited for would be missing from the word.
    p = PseudoConsole(f'cmd.exe /d /q /s /k ""{exe}""')
    try:
        told = p.shows(b"MCP") and p.shows(b">")
        time.sleep(0.5)
        p.type(b"exit\r")
        check("typed in a terminal", told and p.ended(10), p.text)
    finally:
        p.close()
    if failed:
        print(f"start ways: {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
