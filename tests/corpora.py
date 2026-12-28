"""Run local upstream test archives through the installed Landmark SDK.

Supply JSONTestSuite's tar.gz, W3C xmlts20080827.zip and NIST's
shabytetestvectors.zip in that order. No downloads, extraction by archive
pathname, executable fixtures or vendored third-party data are required.
"""
from collections import Counter
from pathlib import Path
import os
import re
import subprocess
import sys
import tarfile
import tempfile
import zipfile


def cases(json_archive, xml_archive, sha_archive):
    """Select definitive cases within the SDK's document and encoding limits."""
    with tarfile.open(json_archive) as tests:
        for entry in tests:
            match = re.search(r"/test_parsing/([yn])_.*\.json$", entry.name)
            if match and entry.isfile() and entry.size <= 1048576:
                yield "json-" + match[1], entry.name, tests.extractfile(entry).read()
    with zipfile.ZipFile(xml_archive) as tests:
        for entry in tests.infolist():
            match = re.fullmatch(r"xmlconf/xmltest/(valid|not-wf)/sa/\d+\.xml", entry.filename)
            if not match or entry.file_size > 1048576:
                continue
            data = tests.read(entry)
            # Landmark does not process DTDs or alternate encodings.
            if b"<!DOCTYPE" in data or b"encoding" in data or b"\0" in data:
                continue
            try:
                data.decode("utf8")
            except UnicodeDecodeError:
                continue
            yield "xml-y" if match[1] == "valid" else "xml-n", entry.filename, data
    with zipfile.ZipFile(sha_archive) as tests:
        data = tests.read("shabytetestvectors/SHA256ShortMsg.rsp").decode("ascii")
        for bits, msg, md in re.findall(r"Len = (\d+)\s+Msg = (\w+)\s+MD = (\w+)", data):
            # The zero-length case uses 00 as an empty-message placeholder.
            message = bytes.fromhex(msg) if int(bits) else b""
            if len(message) * 8 != int(bits) or len(md) != 64:
                raise ValueError("Invalid SHA-256 vector")
            yield "sha-" + md.lower(), "SHA256ShortMsg Len=" + bits, message


def main():
    """Compile once and map numeric failure labels back to upstream cases."""
    sdk = Path(os.environ["LMK_HOME"]).resolve()
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        (root / "src").mkdir()
        (root / "config.json").write_text('{"name":"corpus","type":"app"}')
        source = Path(__file__).parent / "fixtures/corpus.lmk"
        (root / "src/main.lmk").write_bytes(source.read_bytes())
        names = {}
        counts = Counter()
        for prefix, name, data in cases(*sys.argv[1:]):
            label = f"{prefix}-{len(names)}"
            names[label] = name
            counts[prefix.split("-")[0]] += 1
            (root / label).write_bytes(data)
        if min(counts["json"], counts["xml"], counts["sha"]) == 0:
            raise ValueError("No cases found for one or more suites")
        subprocess.run([sdk / "bin/lmc", "build", "--debug", "--sanitize", "-O3"],
                       cwd=root, check=True)
        result = subprocess.run([root / "build/debug/corpus", *names], cwd=root,
                                check=True, text=True, stdout=subprocess.PIPE, timeout=90,
                                env=dict(os.environ, UBSAN_OPTIONS="halt_on_error=1"))
        for label in result.stdout.splitlines():
            print("FAIL", names.get(label, label))
        print(dict(counts))
        return int(bool(result.stdout))


if __name__ == "__main__":
    sys.exit(main())
