#!/usr/bin/env python3
"""Add the support for a TPM to a platform: tpm.py <Spi|Rp1Spi|Mmio> <.dsc> <.fdf> <file with SecurityStubDxe in it>"""
import os
import sys

TPM = "Platform/RaspberryPi/Tpm"
HASHES = "".join(f"      NULL|SecurityPkg/Library/HashInstanceLib{h}/HashInstanceLib{h}.inf\n" for h in ("Sha1", "Sha256", "Sha384", "Sha512"))
TCG2 = "SecurityPkg/Tcg/Tcg2Dxe/Tcg2Dxe.inf"
FIRMWARE = f"{TPM}/TpmFirmwareDxe/TpmFirmwareDxe.inf"
VERIFY = "      NULL|SecurityPkg/Library/DxeImageVerificationLib/DxeImageVerificationLib.inf\n"
MEASURE = "      NULL|SecurityPkg/Library/DxeTpm2MeasureBootLib/DxeTpm2MeasureBootLib.inf\n"
# Older versions of EDK2 have this in Tpm2CommandLib
HELP = "SecurityPkg/Library/Tpm2HelpLib/Tpm2HelpLib.inf"
VARIABLES = "  INF MdeModulePkg/Universal/Variable/RuntimeDxe/VariableRuntimeDxe.inf\n"


def insert(path, after, text):
    with open(path, encoding="utf-8") as f:
        content = f.read()
    if content.count(after) != 1:
        sys.exit(f"{path}: no place for the TPM")
    with open(path, "w", encoding="utf-8") as f:
        f.write(content.replace(after, after + text))


transport, dsc, fdf, security = sys.argv[1:]
help_lib = f"  Tpm2HelpLib|{HELP}\n" if os.path.exists(f"edk2/{HELP}") else ""
insert(security, VERIFY, MEASURE)
insert(fdf, VARIABLES, f"  INF {TCG2}\n  INF {FIRMWARE}\n")
# gEfiTpmDeviceInstanceTpm20DtpmGuid: a separate TPM 2.0 chip. Tcg2Dxe stops by itself when there is none.
with open(dsc, "a", encoding="utf-8") as f:
    f.write(f"""
[LibraryClasses.common]
  Tpm2CommandLib|SecurityPkg/Library/Tpm2CommandLib/Tpm2CommandLib.inf
{help_lib}  Tcg2PhysicalPresenceLib|{TPM}/Tcg2PhysicalPresenceLib/Tcg2PhysicalPresenceLib.inf

[LibraryClasses.common.DXE_DRIVER]
  Tpm2DeviceLib|SecurityPkg/Library/Tpm2DeviceLibTcg2/Tpm2DeviceLibTcg2.inf

[PcdsFixedAtBuild.common]
  gEfiSecurityPkgTokenSpaceGuid.PcdTpmInstanceGuid|{{0x5a, 0xf2, 0x6b, 0x28, 0xc3, 0xc2, 0x8c, 0x40, 0xb3, 0xb4, 0x25, 0xe6, 0x75, 0x8b, 0x73, 0x17}}

[PcdsDynamicDefault.common]
  gEfiSecurityPkgTokenSpaceGuid.PcdTcg2HashAlgorithmBitmap|0xFFFFFFFF
  gEfiSecurityPkgTokenSpaceGuid.PcdTpm2HashMask|0
  gEfiSecurityPkgTokenSpaceGuid.PcdTpm2AcpiTableLaml|0
  gEfiSecurityPkgTokenSpaceGuid.PcdTpm2AcpiTableLasa|0

[Components.common]
  {TCG2} {{
    <LibraryClasses>
      HashLib|SecurityPkg/Library/HashLibBaseCryptoRouter/HashLibBaseCryptoRouterDxe.inf
      Tpm2DeviceLib|{TPM}/Tpm2DeviceLib/Tpm2DeviceLib{transport}.inf
{HASHES}  }}
  {FIRMWARE}
""")
