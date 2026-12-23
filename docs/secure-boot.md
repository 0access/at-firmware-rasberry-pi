# Secure Boot and signed boot

Two options of the build, both off by default. They protect different steps, and you can use them together:

| Option | Who checks | What | Boards |
| --- | --- | --- | --- |
| `signed-boot` | the boot loader in the EEPROM | this firmware and its settings | 4, 5 |
| `secure-boot` | this firmware | the EFI program that it starts, such as iPXE or a Linux boot loader | all |

With only `secure-boot`, somebody who can change the files on the TFTP server or the SD card can put other firmware there.
Use both to close that gap. To measure what starts instead of stopping it, see [Trusted boot with a TPM](tpm.md).

## Build

```sh
scripts/keys.sh create                                  # once; makes keys/. For ECDSA: create p256, p384 or p521
scripts/firmware.sh build rpi4 secure-boot signed-boot
tests/files.sh rpi4 release-secure-boot-signed-boot
```

Keep a copy of `keys/` in a safe place, such as a password manager. It is not in Git. Everyone with the private keys
can sign software for your machines, and without them you cannot make an update. The build never puts them in a container or
in the firmware; only `keys.sh sign` gives the `db` key to a temporary container without network.

To use certificates of your own CA, see [below](#your-own-ca-and-certificates).

## Secure Boot

The certificates are in the firmware from the first start, so this works without an SD card too. Only your own key is
trusted, not the ones of Microsoft. **Everything that UEFI starts has to be signed with it**:

```sh
scripts/keys.sh sign snp-arm64.efi snp-arm64-signed.efi
```

For the Talos machines of at-infra-cluster-bootstrap that is more than the iPXE program: iPXE lets UEFI check the kernel as well. Sign
both, and serve the signed files, before you use this firmware there.

Somebody with a keyboard or a serial cable can still turn Secure Boot off in the setup screen.

## Your own CA and certificates

Set the paths in `.env`. They can point to any folder; `keys/` is not in Git. For example:

```sh
SECURE_BOOT_PK=keys/company-ca.crt
SECURE_BOOT_KEK=keys/company-ca.crt
SECURE_BOOT_DB=keys/company-ca.crt
SIGNING_KEY=keys/signing.key
SIGNING_CERT=keys/signing-chain.crt
```

| Setting | What |
| --- | --- |
| `SECURE_BOOT_PK` | the owner: one certificate |
| `SECURE_BOOT_KEK` | who may change the list of trusted certificates |
| `SECURE_BOOT_DB` | trusted certificates: a program starts when one of these, or a certificate that it issued, signed the program |
| `SIGNING_KEY`, `SIGNING_CERT` | what `scripts/keys.sh sign` uses; the certificate first, then those of intermediate CAs |
| `SIGNED_BOOT_KEY` | the key for `signed-boot` |

- Certificates are PEM or DER. The keys are RSA, ECDSA (P-256, P-384 or P-521), or [ML-DSA-87](#a-post-quantum-ca) for a CA. They
  can be mixed: a P-384 CA can issue a certificate with a P-256 key.
- `SECURE_BOOT_KEK` and `SECURE_BOOT_DB` can have several files, with spaces between them. A build only needs the certificates,
  so the private key of the CA can stay where it is.
- `keys.sh sign` refuses a certificate that this firmware would not accept.
- **Use a CA that only issues certificates for signing software.** UEFI does not look at the purpose of a certificate or at
  its dates: with the general CA of a company, everyone with a certificate for a web server could sign a boot loader.
- You can replace the signing certificate without a new firmware. There is no setting to revoke one: to stop an old
  certificate, trust a new (intermediate) CA and build the firmware again.
- To also trust programs that Microsoft signed, add the file with its UEFI CA to `SECURE_BOOT_DB`.

### A post-quantum CA

The root CA can have an ML-DSA-87 key, on every board. EDK2 does not have ML-DSA-44 and 65. The certificate that signs
programs needs an RSA or ECDSA key, so put an intermediate CA with such a key below the root. `SECURE_BOOT_*` can be one of these
two:

- The ML-DSA root CA. You can replace the intermediate CA without new firmware, but you cannot revoke an old one.
- The RSA or ECDSA intermediate CA. A new one needs new firmware, and then the old one no longer works.

Notes:

- Put the certificate of the intermediate CA in `SIGNING_CERT`, after the first one.
- Each setting has room for 10 KB: one certificate with ML-DSA-87 (7.5 KB) and some others.
- **This does not make the boot safe against a quantum computer.** It protects who can make an intermediate CA. The signature
  of the programs is still RSA or ECDSA, and a quantum computer can break both. The same goes for `signed-boot`.

The OpenSSL library with elliptic curves that the firmware uses has no ML-DSA. `builder/ml-dsa.py` adds it.

`tests/secureboot.sh` tests this in an emulator, also with the EDK2 of the Raspberry Pi 5. It has not been tried on a board.

## Signed boot

This cannot use a CA: the Raspberry Pi compares with one RSA key of 2048 bits, `SIGNED_BOOT_KEY`. It can be your own key.

The zip has `boot.img`, with all files in it, its signature `boot.sig`, and a `config.txt`. Put those three on the TFTP server
or the FAT32 partition, in place of the separate files. Changes in the setup screen are never saved.

As they are, the Raspberry Pi starts these files without checking them. To turn the check on, its EEPROM needs your public
key (`boot.pub`, next to the zip): see
[secure-boot-recovery](https://github.com/raspberrypi/usbboot/blob/master/secure-boot-recovery/README.md) of Raspberry Pi. Try
it on one board first.

**Careful:** that procedure can also lock the key in the chip (`program_pubkey=1`). This cannot be undone: the board then only
starts software that is signed with this key, for ever. Nothing in this repository does that for you.
