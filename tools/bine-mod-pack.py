#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 bine contributors
# SPDX-License-Identifier: 0BSD
"""bine-mod-pack: Ed25519 keygen, signing, verification, and packaging tool for bine mods.

Format compatible with examples/mods/05-package-signed/mod.sig and scripts/mod_install.py:
  - Signature payload: b"bine-mod-signature-v1\\n" + manifest_sha256 + b"\\n" +
    sorted(name.encode("utf-8") + b"\\0" + sha256_hex.encode("ascii") + b"\\n")
  - mod.sig JSON: format=1, algorithm="ed25519", manifest_sha256, files, public_key (b64), signature (b64).

Signing/verification uses Python `cryptography` if installed, `openssl` CLI if available,
and falls back to pure-Python RFC 8032 Ed25519 so it works with zero external dependencies.
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import secrets
import shutil
import subprocess
import sys
import tempfile
import zipfile

SIGNATURE_FORMAT = 1
SIGNATURE_PREFIX = b"bine-mod-signature-v1\n"

# ASN.1 DER wrappers for standard Ed25519 PEM files (RFC 8410).
_PKCS8_PREFIX = bytes.fromhex("302e020100300506032b657004220420")
_SPKI_PREFIX = bytes.fromhex("302a300506032b6570032100")

# --- Pure-Python RFC 8032 Ed25519 (0BSD) ---------------------------------------------------------
_P = 2**255 - 19
_L = 2**252 + 27742317777372353535851937790883648493
_D = (-121665 * pow(121666, _P - 2, _P)) % _P
_I = pow(2, (_P - 1) // 4, _P)


def _inv(x: int) -> int:
    return pow(x, _P - 2, _P)


def _xrecover(y: int):
    xx = (y * y - 1) * _inv(_D * y * y + 1) % _P
    x = pow(xx, (_P + 3) // 8, _P)
    if (x * x - xx) % _P:
        x = x * _I % _P
    if (x * x - xx) % _P:
        return None
    if x % 2:
        x = _P - x
    return x


_BY = 4 * _inv(5) % _P
_BX = _xrecover(_BY)
_B = (_BX, _BY)


def _edwards_add(p, q):
    x1, y1 = p
    x2, y2 = q
    denom = _D * x1 * x2 * y1 * y2 % _P
    return (
        (x1 * y2 + x2 * y1) * _inv(1 + denom) % _P,
        (y1 * y2 + x1 * x2) * _inv(1 - denom) % _P,
    )


def _scalarmult(p, e: int):
    result = (0, 1)
    addend = p
    while e > 0:
        if e & 1:
            result = _edwards_add(result, addend)
        addend = _edwards_add(addend, addend)
        e >>= 1
    return result


def _decode_point(encoded: bytes):
    if len(encoded) != 32:
        return None
    value = int.from_bytes(encoded, "little")
    sign = value >> 255
    y = value & ((1 << 255) - 1)
    if y >= _P:
        return None
    x = _xrecover(y)
    if x is None:
        return None
    if (x & 1) != sign:
        x = _P - x
    return (x, y)


def _encode_point(point) -> bytes:
    x, y = point
    return (y | ((x & 1) << 255)).to_bytes(32, "little")


def _secret_expand(seed: bytes) -> tuple[int, bytes]:
    if len(seed) != 32:
        raise ValueError("Ed25519 private seed must be 32 bytes")
    h = hashlib.sha512(seed).digest()
    a = int.from_bytes(h[:32], "little")
    a &= (1 << 254) - 8
    a |= 1 << 254
    return a, h[32:]


def _pure_public_key(seed: bytes) -> bytes:
    a, _ = _secret_expand(seed)
    return _encode_point(_scalarmult(_B, a))


def _pure_sign(seed: bytes, message: bytes) -> bytes:
    a, prefix = _secret_expand(seed)
    pub = _encode_point(_scalarmult(_B, a))
    r = int.from_bytes(hashlib.sha512(prefix + message).digest(), "little") % _L
    r_point = _encode_point(_scalarmult(_B, r))
    h = int.from_bytes(hashlib.sha512(r_point + pub + message).digest(), "little") % _L
    s = (r + h * a) % _L
    return r_point + s.to_bytes(32, "little")


def _pure_verify(public_key: bytes, message: bytes, signature: bytes) -> bool:
    if len(public_key) != 32 or len(signature) != 64:
        return False
    a = _decode_point(public_key)
    r = _decode_point(signature[:32])
    if a is None or r is None:
        return False
    s = int.from_bytes(signature[32:], "little")
    if s >= _L:
        return False
    h = int.from_bytes(hashlib.sha512(signature[:32] + public_key + message).digest(), "little") % _L
    return _encode_point(_scalarmult(_B, s)) == _encode_point(_edwards_add(r, _scalarmult(a, h)))


# --- PEM / Raw key encoding & cryptography / openssl backends -----------------------------------

def _pem_encode(label: str, der: bytes) -> str:
    b64 = base64.encodebytes(der).decode("ascii").replace("\n", "")
    lines = [b64[i : i + 64] for i in range(0, len(b64), 64)]
    return f"-----BEGIN {label}-----\n" + "\n".join(lines) + f"\n-----END {label}-----\n"


def _pem_decode(text: str, label: str) -> bytes | None:
    begin = f"-----BEGIN {label}-----"
    end = f"-----END {label}-----"
    if begin not in text or end not in text:
        return None
    body = text.split(begin, 1)[1].split(end, 1)[0]
    return base64.b64decode("".join(body.split()))


def _load_private_seed(path: Path) -> bytes:
    raw = path.read_bytes()
    text = raw.decode("utf-8", errors="ignore").strip()
    der = _pem_decode(text, "PRIVATE KEY")
    if der is not None:
        if der.startswith(_PKCS8_PREFIX) and len(der) == len(_PKCS8_PREFIX) + 32:
            return der[len(_PKCS8_PREFIX) :]
        try:
            from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
            from cryptography.hazmat.primitives.serialization import (
                Encoding,
                NoEncryption,
                PrivateFormat,
                load_pem_private_key,
            )

            key = load_pem_private_key(raw, password=None)
            if isinstance(key, Ed25519PrivateKey):
                return key.private_bytes(Encoding.Raw, PrivateFormat.Raw, NoEncryption())
        except Exception:
            pass
        raise ValueError(f"{path}: unsupported private key PEM format")
    if len(raw) == 32:
        return raw
    try:
        decoded = base64.b64decode(text, validate=True)
        if len(decoded) == 32:
            return decoded
    except Exception:
        pass
    raise ValueError(f"{path}: expected Ed25519 PKCS#8 PEM or 32-byte seed")


def _load_public_key(spec: str) -> bytes:
    p = Path(spec)
    if p.is_file():
        raw = p.read_bytes()
        text = raw.decode("utf-8", errors="ignore").strip()
        der = _pem_decode(text, "PUBLIC KEY")
        if der is not None and der.startswith(_SPKI_PREFIX) and len(der) == len(_SPKI_PREFIX) + 32:
            return der[len(_SPKI_PREFIX) :]
        if len(raw) == 32:
            return raw
        decoded = base64.b64decode(text, validate=True)
        if len(decoded) == 32:
            return decoded
        raise ValueError(f"{p}: invalid Ed25519 public key")
    decoded = base64.b64decode(spec, validate=True)
    if len(decoded) != 32:
        raise ValueError("public key must be 32 bytes")
    return decoded


def ed25519_sign_message(seed: bytes, message: bytes) -> tuple[bytes, bytes]:
    try:
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
        from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

        priv = Ed25519PrivateKey.from_private_bytes(seed)
        pub = priv.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)
        return pub, priv.sign(message)
    except ImportError:
        pass

    openssl = shutil.which("openssl")
    if openssl:
        try:
            with tempfile.TemporaryDirectory(prefix="bine-ed25519-") as tmp:
                tmp_path = Path(tmp)
                priv_pem = tmp_path / "priv.pem"
                msg_bin = tmp_path / "msg.bin"
                sig_bin = tmp_path / "msg.sig"
                priv_pem.write_text(_pem_encode("PRIVATE KEY", _PKCS8_PREFIX + seed), encoding="utf-8")
                msg_bin.write_bytes(message)
                subprocess.run(
                    [openssl, "pkeyutl", "-sign", "-inkey", str(priv_pem), "-rawin",
                     "-in", str(msg_bin), "-out", str(sig_bin)],
                    check=True,
                    capture_output=True,
                )
                return _pure_public_key(seed), sig_bin.read_bytes()
        except (subprocess.CalledProcessError, OSError):
            pass

    return _pure_public_key(seed), _pure_sign(seed, message)


def ed25519_verify_message(public_key: bytes, message: bytes, signature: bytes) -> bool:
    try:
        from cryptography.exceptions import InvalidSignature
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey

        pub = Ed25519PublicKey.from_public_bytes(public_key)
        try:
            pub.verify(signature, message)
            return True
        except InvalidSignature:
            return False
    except ImportError:
        pass

    openssl = shutil.which("openssl")
    if openssl and len(public_key) == 32 and len(signature) == 64:
        try:
            with tempfile.TemporaryDirectory(prefix="bine-ed25519-") as tmp:
                tmp_path = Path(tmp)
                pub_pem = tmp_path / "pub.pem"
                msg_bin = tmp_path / "msg.bin"
                sig_bin = tmp_path / "msg.sig"
                pub_pem.write_text(_pem_encode("PUBLIC KEY", _SPKI_PREFIX + public_key), encoding="utf-8")
                msg_bin.write_bytes(message)
                sig_bin.write_bytes(signature)
                res = subprocess.run(
                    [openssl, "pkeyutl", "-verify", "-pubin", "-inkey", str(pub_pem), "-rawin",
                     "-in", str(msg_bin), "-sigfile", str(sig_bin)],
                    capture_output=True,
                )
                return res.returncode == 0
        except OSError:
            pass

    return _pure_verify(public_key, message, signature)


# --- Package hashing & commands ------------------------------------------------------------------

def _sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _package_files(root: Path) -> list[str]:
    return sorted(
        path.relative_to(root).as_posix()
        for path in root.rglob("*")
        if path.is_file()
        and not path.is_symlink()
        and not (path.parent == root and path.name == "mod.sig")
    )


def _signature_message(root: Path, files: dict[str, str], manifest_hash: str) -> bytes:
    message = bytearray(SIGNATURE_PREFIX)
    message += manifest_hash.encode("ascii") + b"\n"
    for name in sorted(files):
        path = root.joinpath(*name.split("/"))
        message += name.encode("utf-8") + b"\0"
        message += _sha256_hex(path.read_bytes()).encode("ascii") + b"\n"
    return bytes(message)


def cmd_keygen(args: argparse.Namespace) -> int:
    seed = secrets.token_bytes(32)
    pub = _pure_public_key(seed)
    priv_path = Path(args.priv)
    pub_path = Path(args.pub)
    priv_path.parent.mkdir(parents=True, exist_ok=True)
    pub_path.parent.mkdir(parents=True, exist_ok=True)
    priv_path.write_text(_pem_encode("PRIVATE KEY", _PKCS8_PREFIX + seed), encoding="utf-8")
    os.chmod(priv_path, 0o600)
    pub_path.write_text(_pem_encode("PUBLIC KEY", _SPKI_PREFIX + pub), encoding="utf-8")
    print(f"Generated Ed25519 keypair: private={priv_path}, public={pub_path}")
    print(f"public_key_b64={base64.b64encode(pub).decode('ascii')}")
    return 0


def sign_directory(root: Path, key_path: Path) -> Path:
    manifest_path = root / "mod.toml"
    if not manifest_path.is_file():
        raise RuntimeError(f"{root}: missing mod.toml")
    seed = _load_private_seed(key_path)
    file_list = _package_files(root)
    files_map = {name: _sha256_hex(root.joinpath(*name.split("/")).read_bytes()) for name in file_list}
    manifest_hash = files_map["mod.toml"]
    message = _signature_message(root, files_map, manifest_hash)
    pub, sig = ed25519_sign_message(seed, message)
    payload = {
        "algorithm": "ed25519",
        "files": files_map,
        "format": SIGNATURE_FORMAT,
        "manifest_sha256": manifest_hash,
        "public_key": base64.b64encode(pub).decode("ascii"),
        "signature": base64.b64encode(sig).decode("ascii"),
    }
    sig_path = root / "mod.sig"
    sig_path.write_text(json.dumps(payload, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return sig_path


def verify_directory(root: Path, expected_pubkey: bytes | None = None) -> str:
    manifest_path = root / "mod.toml"
    sig_path = root / "mod.sig"
    if not manifest_path.is_file():
        raise RuntimeError(f"{root}: missing mod.toml")
    if not sig_path.is_file():
        raise RuntimeError(f"{root}: missing mod.sig")
    data = json.loads(sig_path.read_text(encoding="utf-8"))
    if data.get("format") != SIGNATURE_FORMAT or data.get("algorithm") != "ed25519":
        raise RuntimeError("mod.sig: unsupported format/algorithm")
    public_key = base64.b64decode(data["public_key"], validate=True)
    signature = base64.b64decode(data["signature"], validate=True)
    files = data["files"]
    manifest_hash = data["manifest_sha256"]
    if expected_pubkey is not None and public_key != expected_pubkey:
        raise RuntimeError("mod.sig: public key does not match expected key")
    if _sha256_hex(manifest_path.read_bytes()) != manifest_hash:
        raise RuntimeError("mod.sig: mod.toml SHA-256 mismatch")
    actual = _package_files(root)
    expected = sorted(files)
    if actual != expected:
        raise RuntimeError(f"mod.sig: file list mismatch (actual={actual}, expected={expected})")
    for name in expected:
        digest = _sha256_hex(root.joinpath(*name.split("/")).read_bytes())
        if digest != files[name].lower():
            raise RuntimeError(f"mod.sig: SHA-256 mismatch for {name}")
    message = _signature_message(root, files, manifest_hash)
    if not ed25519_verify_message(public_key, message, signature):
        raise RuntimeError("mod.sig: Ed25519 signature verification failed")
    return data["public_key"]


def cmd_sign(args: argparse.Namespace) -> int:
    root = Path(args.mod_dir)
    sig_path = sign_directory(root, Path(args.key))
    print(f"Signed {sig_path}")
    return 0


def cmd_verify(args: argparse.Namespace) -> int:
    target = Path(args.target)
    expected_pub = _load_public_key(args.pubkey) if args.pubkey else None
    if target.is_dir():
        pub_b64 = verify_directory(target, expected_pub)
    elif zipfile.is_zipfile(target):
        with tempfile.TemporaryDirectory(prefix="bine-verify-") as tmp:
            with zipfile.ZipFile(target) as zf:
                zf.extractall(tmp)
            pub_b64 = verify_directory(Path(tmp), expected_pub)
    else:
        raise RuntimeError(f"{target}: not a directory or ZIP archive")
    print(f"Verified {target} (public_key={pub_b64})")
    return 0


def cmd_pack(args: argparse.Namespace) -> int:
    src = Path(args.mod_dir)
    if not (src / "mod.toml").is_file():
        raise RuntimeError(f"{src}: missing mod.toml")
    out_zip = Path(args.out)
    out_zip.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="bine-pack-") as tmp:
        stage = Path(tmp) / "pkg"
        shutil.copytree(src, stage)
        if args.key:
            sign_directory(stage, Path(args.key))
        elif (stage / "mod.sig").is_file():
            verify_directory(stage)
        with zipfile.ZipFile(out_zip, "w", compression=zipfile.ZIP_DEFLATED) as zf:
            for path in sorted(stage.rglob("*")):
                if path.is_file() and not path.is_symlink():
                    zf.write(path, path.relative_to(stage).as_posix())
    print(f"Packed {out_zip}")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Package and Ed25519-sign bine mod folders.")
    sub = parser.add_subparsers(dest="command", required=True)

    p_keygen = sub.add_parser("keygen", help="generate an Ed25519 keypair (PKCS#8/SPKI PEM)")
    p_keygen.add_argument("--priv", required=True, help="output private key PEM path")
    p_keygen.add_argument("--pub", required=True, help="output public key PEM path")
    p_keygen.set_defaults(func=cmd_keygen)

    p_sign = sub.add_parser("sign", help="write mod.sig for a mod directory")
    p_sign.add_argument("mod_dir", help="mod directory containing mod.toml")
    p_sign.add_argument("--key", required=True, help="private Ed25519 key PEM or 32-byte seed")
    p_sign.set_defaults(func=cmd_sign)

    p_verify = sub.add_parser("verify", help="verify mod.sig in a directory or ZIP package")
    p_verify.add_argument("target", help="mod directory or .zip package")
    p_verify.add_argument("--pubkey", default=None, help="optional expected public key PEM/base64")
    p_verify.set_defaults(func=cmd_verify)

    p_pack = sub.add_parser("pack", help="pack (and optionally sign) a mod directory into a ZIP")
    p_pack.add_argument("mod_dir", help="mod directory containing mod.toml")
    p_pack.add_argument("--out", required=True, help="output .zip archive path")
    p_pack.add_argument("--key", default=None, help="optional private Ed25519 key to sign before packing")
    p_pack.set_defaults(func=cmd_pack)

    args = parser.parse_args(argv)
    try:
        return args.func(args)
    except Exception as exc:
        print(f"bine-mod-pack: error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
