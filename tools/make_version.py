"""Generate a Win32 .res file containing VERSIONINFO, without any SDK.

tcc ships no resource compiler, so the VERSIONINFO block is assembled here in
plain Python and wrapped in the classic 32-bit .res container:

    DWORD DataSize | DWORD HeaderSize | 22-byte header | data

Run:  python tools/make_version.py  ->  src/version.res
"""

import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "src" / "version.res"

COMPANY = "ZetaPet"
PRODUCT = "ZetaPet Desktop Pet"
DESCRIPTION = "ZetaPet - pure C desktop pet"
VERSION = (1, 0, 0, 0)
INTERNAL = "deskpet"


def pad4(b: bytes) -> bytes:
    while len(b) % 4:
        b += b"\0"
    return b


def w(s: str) -> bytes:
    return s.encode("utf-16-le")


def block(key: str, value: bytes = b"", value_len: int = None, wtype: int = 0, children: bytes = b"") -> bytes:
    """One VS_VERSIONINFO node: wLength, wValueLength, wType, szKey, pad, value, pad, children."""
    if value_len is None:
        value_len = len(value) // 4 if wtype == 1 else len(value)
    head = struct.pack("<HHH", 0, value_len, wtype) + w(key) + b"\0\0"
    head = pad4(head)
    body = head + value
    body = pad4(body) + children
    body = pad4(body)
    return struct.pack("<H", len(body)) + body[2:]


def string_node(name: str, text: str) -> bytes:
    v = w(text)
    return block(name, v, value_len=len(v) // 2, wtype=1)


def build_versioninfo() -> bytes:
    fms = (VERSION[0] << 16) | VERSION[1]
    fls = (VERSION[2] << 16) | VERSION[3]
    fixed = struct.pack(
        "<13I",
        0xFEEF04BD,      # dwSignature
        0x00010000,      # dwStrucVersion
        fms,             # dwFileVersionMS
        fls,             # dwFileVersionLS
        fms,             # dwProductVersionMS
        fls,             # dwProductVersionLS
        0x0000003F,      # dwFileFlagsMask
        0x00000000,      # dwFileFlags
        0x00040004,      # dwFileOS = VOS_NT_WINDOWS32
        0x00000001,      # dwFileType = VFT_APP
        0x00000000,      # dwFileSubtype
        0x00000000,      # dwFileDateMS
        0x00000000,      # dwFileDateLS
    )

    strings = b"".join([
        string_node("CompanyName", COMPANY),
        string_node("FileDescription", DESCRIPTION),
        string_node("FileVersion", ".".join(str(x) for x in VERSION)),
        string_node("InternalName", INTERNAL),
        string_node("OriginalFilename", INTERNAL + ".exe"),
        string_node("ProductName", PRODUCT),
        string_node("ProductVersion", ".".join(str(x) for x in VERSION)),
        string_node("LegalCopyright", "free to use"),
    ])
    string_table = block("080404b0", wtype=1, children=strings)   # zh-CN, Unicode
    string_file_info = block("StringFileInfo", wtype=1, children=string_table)

    var = block("Translation", struct.pack("<I", 0x080404B0), value_len=4, wtype=0)
    var_file_info = block("VarFileInfo", wtype=1, children=var)

    return block("VS_VERSION_INFO", fixed, value_len=52, wtype=0,
                 children=string_file_info + var_file_info)


def build_res(data: bytes) -> bytes:
    header = struct.pack(
        "<HHIHHII",
        16,        # Type  = RT_VERSION
        1,         # Name  = 1
        0,         # DataVersion
        0x0030,    # MemoryFlags = MOVEABLE | PURE
        0x0804,    # LanguageId  = zh-CN
        0,         # Version
        0,         # Characteristics
    )
    return struct.pack("<II", len(data), len(header)) + header + data


def main() -> int:
    data = build_versioninfo()
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_bytes(build_res(data))
    print(f"wrote {OUT} ({OUT.stat().st_size} bytes, versioninfo {len(data)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
