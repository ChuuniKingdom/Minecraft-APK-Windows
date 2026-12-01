#!/usr/bin/env python3
"""rsa_key_compare - compare a public key hardcoded in a binary with the key
an APK is signed with.

Written by LYRA (linker/core lane) while chasing the CoHTML license check in
libminecraftpe.so. The question it answers: does the guest verify the license
against Mojang's key, or against the key the APK happens to be signed with?

Two inputs:
  * a guest library and the offset of a DER SubjectPublicKeyInfo inside it
  * an APK's META-INF/*.RSA (a PKCS#7 SignedData blob)

The script prints the RSA modulus of both and says whether they are the same
key. For the shipped APK the answer is that they are *different* keys, which
means the APK's signature plays no part in the license check.

The scanned files are untrusted data (an extracted Android library and an
extracted APK), so the script is kept in its own directory, takes the paths
as arguments and never imports anything from the scanned files' directory.

Usage:
    python -I rsa_key_compare.py <library> <spki_offset_hex> <rsa_file>

Example (the shipped APK):
    python -I rsa_key_compare.py libminecraftpe.so 28434c0 META-INF/ANDROID.RSA

    guest blob at 0x28434c0: tag=0x30 length=290 total=294
    guest hardcoded key    modulus 256 bytes  sha256(modulus)=99cdb35b...
    APK signing key        modulus 256 bytes  sha256(modulus)=9be0d75b...
    RESULT: the guest hardcodes a DIFFERENT key than the APK is signed with
"""

import hashlib
import sys


def read_tlv(data, offset):
    """Return (offset, tag, content_start, content_end, next_offset)."""
    tag = data[offset]
    length = data[offset + 1]
    cursor = offset + 2
    if length & 0x80:
        count = length & 0x7F
        length = int.from_bytes(data[cursor:cursor + count], "big")
        cursor += count
    return offset, tag, cursor, cursor + length, cursor + length


def children(data, start, end):
    """Yield (offset, tag, content_start, content_end) for each TLV in a range."""
    cursor = start
    while cursor < end:
        offset, tag, content, content_end, nxt = read_tlv(data, cursor)
        yield offset, tag, content, content_end
        cursor = nxt


def parse_spki(data, start, end):
    """Pull the RSA modulus out of a DER SubjectPublicKeyInfo."""
    for _, tag, content, content_end in children(data, start, end):
        if tag != 0x03:
            continue
        bits = data[content + 1:content_end]          # skip the unused-bits byte
        inner = read_tlv(bits, 0)
        for _, itag, icontent, icontent_end in children(bits, inner[2], inner[3]):
            if itag != 0x02:
                continue
            return bits[icontent:icontent_end].lstrip(b"\x00")
    return None


def extract_certificate(p7):
    """Pull the first X.509 certificate out of a PKCS#7 SignedData blob."""
    outer = read_tlv(p7, 0)
    for _, tag, content, content_end in children(p7, outer[2], outer[3]):
        if tag != 0xA0:
            continue
        signed = read_tlv(p7, content)
        for _, stag, scontent, scontent_end in children(p7, signed[2], signed[3]):
            if stag != 0xA0:
                continue
            for coffset, ctag, ccontent, ccontent_end in children(p7, scontent, scontent_end):
                if ctag == 0x30:
                    return p7[coffset:ccontent_end]
    return None


def certificate_spki(cert):
    """Pull the SubjectPublicKeyInfo out of a DER certificate."""
    outer = read_tlv(cert, 0)
    for _, tag, content, content_end in children(cert, outer[2], outer[3]):
        if tag != 0x30:
            continue
        fields = list(children(cert, content, content_end))
        index = 1 if (fields and fields[0][1] == 0xA0) else 0
        # serialNumber, signature, issuer, validity, subject, subjectPublicKeyInfo
        target = fields[index + 5]
        return cert[target[0]:target[3]]
    return None


def describe(label, modulus, blob):
    if modulus is None:
        print("%-22s <no modulus found>" % label)
        return
    print("%-22s modulus %d bytes  sha256(modulus)=%s"
          % (label, len(modulus), hashlib.sha256(modulus).hexdigest()))
    if blob is not None:
        print("%-22s sha256(blob)=%s" % ("", hashlib.sha256(blob).hexdigest()))


def main():
    if len(sys.argv) < 4:
        sys.stderr.write(__doc__)
        return 2
    library, offset_arg, rsa_path = sys.argv[1], sys.argv[2], sys.argv[3]

    with open(library, "rb") as handle:
        lib = handle.read()
    with open(rsa_path, "rb") as handle:
        p7 = handle.read()

    offset = int(offset_arg, 16)
    _, spki_tag, spki_content, spki_end, _ = read_tlv(lib, offset)
    blob = lib[offset:spki_end]
    print("guest blob at 0x%x: tag=0x%02x length=%d total=%d"
          % (offset, spki_tag, spki_end - spki_content, len(blob)))
    guest_modulus = parse_spki(lib, spki_content, spki_end)

    cert = extract_certificate(p7)
    if cert is None:
        print("no certificate found in %s" % rsa_path)
        return 1
    spki = certificate_spki(cert)
    if spki is None:
        print("no SubjectPublicKeyInfo found in the certificate")
        return 1
    spki_outer = read_tlv(spki, 0)
    apk_modulus = parse_spki(spki, spki_outer[2], spki_outer[3])

    describe("guest hardcoded key", guest_modulus, blob)
    describe("APK signing key", apk_modulus, None)
    print("")
    if guest_modulus is not None and guest_modulus == apk_modulus:
        print("RESULT: the guest hardcodes THE SAME key the APK is signed with")
    else:
        print("RESULT: the guest hardcodes a DIFFERENT key than the APK is signed with")
    return 0


if __name__ == "__main__":
    sys.exit(main())
