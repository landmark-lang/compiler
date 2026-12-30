"""Check a static ELF with only the core SDK sources and ABI stamps installed.

Run on Linux ARM64, or pass --docker IMAGE to use a local Linux container
on a host that can execute ARM64 binaries. No network access is requested.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile


def verify_elf(path):
    """Require a static AArch64 executable without unresolved global symbols."""
    data = path.read_bytes()
    assert data[:6] == b"\x7fELF\x02\x01"
    assert struct.unpack_from("<HH", data, 16) == (2, 183)
    entry, ph, sh = struct.unpack_from("<QQQ", data, 24)
    ph_size, ph_count, sh_size, sh_count = struct.unpack_from("<HHHH", data, 54)
    assert entry and ph_count
    for i in range(ph_count):
        kind, = struct.unpack_from("<I", data, ph + i * ph_size)
        assert kind not in (2, 3), "dynamic loader or dynamic dependencies"
    for i in range(sh_count):
        section = sh + i * sh_size
        kind, = struct.unpack_from("<I", data, section + 4)
        if kind in (2, 11):
            offset, size = struct.unpack_from("<QQ", data, section + 24)
            for pos in range(offset, offset + size, 24):
                binding, _, index = struct.unpack_from("<BBH", data, pos + 4)
                assert index or not (binding >> 4), "unresolved external symbol"


def run(root, image):
    """Use the production driver for source diagnostics and target linking."""
    sdk = Path(os.environ["LMK_HOME"]).resolve()
    core = (sdk / "std/core.lmk").read_text()
    files = ["std/core.lmk", "std/abi.version", "runtime/include/lmk/abi.h"]
    files += [f"std/{name}.lmk" for name in re.findall(r'import "std:([^"]+)"', core)]
    for name in files:
        (root / name).parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(sdk / name, root / name)
    (root / "src").mkdir()
    # Neither hosted libraries nor host-specific dependencies should be selected.
    (root / "config.json").write_text(
        '{"name":"image","type":"app","prelude":"core","targets":['
        '{"freestanding":false,"c":{"libraries":["absent"]}},'
        '{"os":"macos","dependencies":[{"name":"absent","versionCode":1}]}]}'
    )
    fixture = (Path(__file__).parent / "fixtures/freestanding.lmk").read_text()
    target = root / "build/freestanding/aarch64-linux/debug/image"
    command = [target]
    if image:
        command = ["docker", "run", "--pull=never", "--rm", "--network=none",
                   "--platform=linux/arm64", "-v", f"{target}:/image:ro", image, "/image"]
    for level in ("-O0", "-O3"):
        def build(source, home=root):
            (root / "src/main.lmk").write_text(source)
            return subprocess.run([sdk / "bin/lmc", "build", "--debug", level,
                                   "--freestanding=aarch64-linux"], cwd=root,
                                  env=dict(os.environ, LMK_HOME=str(home)),
                                  capture_output=True, text=True, timeout=60)

        # A mismatched target would send an invalid instruction to the assembler.
        asm = """fn main() {
            if comptime(Target::os() == "linux" && Target::arch() == "aarch64" && Target::freestanding()) {
                let mut n = 40;
                unsafe { asm("add %0, %0, #2" : "+r"(n)); }
                if n != 42 { panic("assembly result"); }
            } else {
                unsafe { asm("invalid_instruction"); }
            }
        }"""
        for source, expected in [(asm, 0), (fixture, 0),
                                 (fixture.replace("view[0] = identity", "view[2] = identity"), 101),
                                 ("fn main(){let mut a=int::max(); a+=1;}", 101)]:
            result = build(source)
            assert result.returncode == 0, result.stderr
            verify_elf(target)
            status = subprocess.run(command, timeout=10).returncode
            assert status == expected, (level, status, expected)
        for source in ['fn main(){Array[int]::ofSize(__local, 3);}',
                       'fn main(){lifetime scratch;}',
                       'fn main(){let f=fn(){};}',
                       'fn main(){let r: Ref[int];}']:
            result = build(source)
            assert result.returncode and "Freestanding" in result.stderr, result.stderr
        # The full SDK makes these names resolvable. Only a reachable
        # hosted service should fail a standalone build.
        for source in ['import "std:async/task"; fn main(){let t: Task[int];}',
                       'import "std:lmk/env"; fn main(){Console::printLine("x");}']:
            result = build(source, sdk)
            assert result.returncode and "Freestanding" in result.stderr, result.stderr
        unused = 'import "std:lmk/env"; fn unused(){Console::printLine("x");} fn main(){}'
        result = build(unused, sdk)
        assert result.returncode == 0, result.stderr
        print(level, "static entry, traps and service diagnostics passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--docker", metavar="IMAGE")
    with tempfile.TemporaryDirectory() as directory:
        run(Path(directory), parser.parse_args().docker)
