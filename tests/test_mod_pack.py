#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 bine contributors
# SPDX-License-Identifier: 0BSD
"""CTest driver for bine-mod-pack.py (keygen, sign, verify, pack, and signed example check)."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def run(cmd: list[str], *, expect_ok: bool = True) -> subprocess.CompletedProcess:
    res = subprocess.run(cmd, text=True, capture_output=True)
    if expect_ok and res.returncode != 0:
        raise AssertionError(f"Command failed ({res.returncode}): {cmd}\nstdout:\n{res.stdout}\nstderr:\n{res.stderr}")
    if not expect_ok and res.returncode == 0:
        raise AssertionError(f"Command unexpectedly succeeded: {cmd}")
    return res


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--tool", required=True)
    parser.add_argument("--signed-example", required=True)
    args = parser.parse_args()

    tool = [sys.executable, args.tool]

    # 1. Verify shipped signed example (05-package-signed/mod.sig).
    run([*tool, "verify", args.signed_example])

    with tempfile.TemporaryDirectory(prefix="bine-mod-pack-test-") as tmp:
        root = Path(tmp)
        priv = root / "test.priv.pem"
        pub = root / "test.pub.pem"

        # 2. Generate keypair.
        run([*tool, "keygen", "--priv", str(priv), "--pub", str(pub)])
        assert priv.is_file() and pub.is_file()

        # 3. Copy mod, sign it, verify directory & pubkey check.
        mod_dir = root / "my-mod"
        shutil.copytree(args.signed_example, mod_dir)
        (mod_dir / "mod.sig").unlink()
        run([*tool, "sign", str(mod_dir), "--key", str(priv)])
        run([*tool, "verify", str(mod_dir), "--pubkey", str(pub)])

        # 4. Pack into ZIP (re-signed) and verify ZIP.
        zip_path = root / "my-mod.zip"
        run([*tool, "pack", str(mod_dir), "--out", str(zip_path), "--key", str(priv)])
        run([*tool, "verify", str(zip_path), "--pubkey", str(pub)])

        # 5. Tamper check must fail verification.
        (mod_dir / "scripts" / "hello.lua").write_text("-- tampered\n", encoding="utf-8")
        run([*tool, "verify", str(mod_dir), "--pubkey", str(pub)], expect_ok=False)

    print("bine-mod-pack CTest: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
