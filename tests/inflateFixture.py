"""Check the native raw DEFLATE writer with an independent decoder."""
from pathlib import Path
import random
import subprocess
import sys
import tempfile
import zlib


def main():
    rng = random.Random(42)
    cases = [b"", b"a", b"abcde" * 14000, bytes(range(256)) * 400,
             b"A" * 258, b"a" * 32768, b"ab" * 16385]
    for size in (4093, 32768, 36861, 131077):
        cases.append(bytes(rng.randrange(256) for _ in range(size)))
    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder) / "source"
        for index, data in enumerate(cases):
            source.write_bytes(data)
            for mode in ("stream", "buffer"):
                output = Path(folder) / f"{mode}-{index}"
                command = [sys.argv[1], str(source), str(output)]
                if mode == "buffer":
                    command.append(mode)
                subprocess.run(command, check=True, timeout=15)
                decoder = zlib.decompressobj(-15)
                result = decoder.decompress(output.read_bytes()) + decoder.flush()
                if result != data or not decoder.eof or decoder.unused_data:
                    raise ValueError(f"Invalid raw DEFLATE member in {mode} case {index}")


if __name__ == "__main__":
    main()
