#!/usr/bin/env python3
"""Turn on ML-DSA-87 in the OpenSSL of EDK2 that the firmware uses: ml-dsa.py <path of edk2>

Secure Boot needs it for a post-quantum CA: docs/secure-boot.md. OpenSSL has the code, but EDK2 leaves it out of:
- OpensslLibFullLite, for the Raspberry Pi 3 and 4: elliptic curves without much else. OpensslLibFull has ML-DSA, but it does not
  fit on the Raspberry Pi 3
- OpensslLibFull of the older EDK2 of the Raspberry Pi 5, which has no OpensslLibFullLite
"""
import os
import sys

LIB = f"{sys.argv[1]}/CryptoPkg/Library/OpensslLib"
IMPLEMENTATIONS = "$(OPENSSL_PATH)/providers/implementations"
SOURCES = [f"$(OPENSSL_PATH)/crypto/ml_dsa/ml_dsa_{n}.c" for n in
           ("encoders", "key", "key_compress", "matrix", "ntt", "params", "sample", "sign")] + [
    f"{IMPLEMENTATIONS}/encode_decode/ml_common_codecs.c",
    f"{IMPLEMENTATIONS}/encode_decode/ml_dsa_codecs.c",
    f"{IMPLEMENTATIONS}/keymgmt/ml_dsa_kmgmt.c",
    f"{IMPLEMENTATIONS}/signature/ml_dsa_sig.c",
    "$(OPENSSL_PATH)/providers/common/der/der_ml_dsa_key.c",
    "$(OPENSSL_GEN_PATH)/providers/common/der/der_ml_dsa_gen.c",
]


def change(name, *changes):
    """Replace every text, which has to be there exactly once"""
    path = f"{LIB}/{name}"
    with open(path, encoding="utf-8") as f:   # this also turns CRLF into LF
        text = f.read()
    for old, new in changes:
        if text.count(old) != 1:
            sys.exit(f"{path}: no place for ML-DSA. Does this version of EDK2 have it already?")
        text = text.replace(old, new)
    with open(path, "w", encoding="utf-8", newline="\r\n") as f:
        f.write(text)


def after(text, new):
    return text, text + new


lite = os.path.exists(f"{LIB}/OpensslLibFullLite.inf")
if lite:
    # EDK2 forgot to say that this one uses configuration-ec-lite.h
    change("OpensslLibFullLite.inf", after("-DEDK2_OPENSSL_NOCAMELLIA=1", " -DEDK2_OPENSSL_LITE=1"))
change("OpensslLibFullLite.inf" if lite else "OpensslLibFull.inf",
       after("  $(OPENSSL_PATH)/crypto/md5/md5_sha1.c\n", "".join(f"  {source}\n" for source in SOURCES)))
change(f"OpensslGen/include/openssl/configuration-ec{'-lite' if lite else ''}.h",
       ("# ifndef OPENSSL_NO_ML_DSA\n#  define OPENSSL_NO_ML_DSA\n# endif\n", ""))
if lite:
    sys.exit()   # the list of algorithms has it already
change("OpensslStub/uefiprov.c",
       after("static const OSSL_ALGORITHM deflt_digests[] = {\n", """\
    { PROV_NAMES_SHAKE_128, "provider=default", ossl_shake_128_functions },
    { PROV_NAMES_SHAKE_256, "provider=default", ossl_shake_256_functions },
"""),
       after("static const OSSL_ALGORITHM deflt_signature[] = {\n", """\
#ifndef OPENSSL_NO_ML_DSA
    { PROV_NAMES_ML_DSA_87, "provider=default", ossl_ml_dsa_87_signature_functions },
#endif
"""),
       after("static const OSSL_ALGORITHM deflt_keymgmt[] = {\n", """\
#ifndef OPENSSL_NO_ML_DSA
    { PROV_NAMES_ML_DSA_87, "provider=default", ossl_ml_dsa_87_keymgmt_functions, PROV_DESCS_ML_DSA_87 },
#endif
"""))
