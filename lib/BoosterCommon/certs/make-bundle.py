#!/usr/bin/env python3
"""Makes ../src/ca_bundle.c, the certificate authorities the ESP32s trust:  make-bundle.py cacert.pem ../src/ca_bundle.c

Needs the `cryptography` package. The format is the one arduino-esp32 2.0 reads: how many, then for each the length of
its name and key, its name, and its public key, ordered by name.
"""
import struct
import sys
import warnings

from cryptography import x509
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

warnings.filterwarnings("ignore")
certs = x509.load_pem_x509_certificates(open(sys.argv[1], "rb").read())
rows = {}
for cert in certs:
    key = cert.public_key().public_bytes(Encoding.DER, PublicFormat.SubjectPublicKeyInfo)
    rows.setdefault(cert.subject.public_bytes(), key)
data = struct.pack(">H", len(rows))
for name in sorted(rows):
    data += struct.pack(">HH", len(name), len(rows[name])) + name + rows[name]
with open(sys.argv[2], "w") as out:
    out.write("// Made by certs/make-bundle.py from Mozilla's list. Don't edit.\n#include <stdint.h>\n")
    out.write(f"const uint8_t booster_ca_bundle[{len(data)}] = {{\n")
    for i in range(0, len(data), 32):
        out.write(",".join(map(str, data[i:i + 32])) + ",\n")
    out.write("};\n")
print(len(rows), "authorities,", len(data), "bytes")
