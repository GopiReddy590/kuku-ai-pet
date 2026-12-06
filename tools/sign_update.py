#!/usr/bin/env python3
"""Signs a Kuku OS firmware image for over-the-air updates.

  tools/sign_update.py pubkey                 prints the public key (hex) and writes the firmware header
  tools/sign_update.py sign xiaozhi.bin       writes kuku-update-<version>.kfw next to the image

The private key stays in ~/.kuku/firmware-signing.pem (never uploaded, never in the project).
A .kfw file is the image followed by a 64 byte ECDSA P-256 signature (r then s) of its SHA-256.
"""
import os, re, subprocess, sys, hashlib, tempfile

KEY = os.path.expanduser('~/.kuku/firmware-signing.pem')
HEADER = os.path.join(os.path.dirname(__file__), '..', 'firmware', 'main', 'ota_public_key.h')
MAX_IMAGE = 0x3f0000

def run(*args, data=None):
    return subprocess.run(args, input=data, capture_output=True, check=True).stdout

def public_point():
    der = run('openssl', 'ec', '-in', KEY, '-pubout', '-outform', 'DER')
    point = der[-65:]
    assert point[0] == 4 and len(point) == 65
    return point

def der_to_raw(der):
    # SEQUENCE { INTEGER r, INTEGER s }
    assert der[0] == 0x30
    i = 2 if der[1] < 0x80 else 2 + (der[1] & 0x7f)
    parts = []
    for _ in range(2):
        assert der[i] == 2
        n = der[i + 1]
        parts.append(der[i + 2:i + 2 + n].lstrip(b'\0').rjust(32, b'\0'))
        i += 2 + n
    assert all(len(p) == 32 for p in parts)
    return parts[0] + parts[1]

def version_of(image):
    # esp_image_header (24) + first segment header (8), then esp_app_desc_t: version at offset 16.
    assert image[0] == 0xE9, 'not an ESP32 app image'
    return image[48:80].split(b'\0')[0].decode()

def main():
    if len(sys.argv) >= 2 and sys.argv[1] == 'pubkey':
        point = public_point()
        rows = [', '.join('0x%02x' % b for b in point[i:i + 13]) for i in range(0, 65, 13)]
        with open(HEADER, 'w') as out:
            out.write('// Public half of the update signing key (tools/sign_update.py pubkey). Safe to publish.\n#pragma once\n#include <stdint.h>\n\nstatic const uint8_t kOtaPublicKey[65] = {\n    ' + ',\n    '.join(rows) + '\n};\n')
        print(point.hex())
    elif len(sys.argv) == 3 and sys.argv[1] == 'sign':
        image = open(sys.argv[2], 'rb').read()
        assert len(image) <= MAX_IMAGE, 'image is bigger than the app slot'
        version = version_of(image)
        assert re.fullmatch(r'\d+\.\d+\.\d+', version), 'unexpected version ' + version
        with tempfile.NamedTemporaryFile() as tmp:
            tmp.write(image); tmp.flush()
            raw = der_to_raw(run('openssl', 'dgst', '-sha256', '-sign', KEY, tmp.name))
        out = os.path.join(os.path.dirname(os.path.abspath(sys.argv[2])), 'kuku-update-%s.kfw' % version)
        open(out, 'wb').write(image + raw)
        print('Wrote', out, '(version %s, %d bytes, sha256 %s)' % (version, len(image), hashlib.sha256(image).hexdigest()[:16]))
    else:
        sys.exit(__doc__)

main()
