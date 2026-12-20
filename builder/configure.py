#!/usr/bin/env python3
"""Change the platform files of edk2-platforms before the build: configure.py <path of the .dsc>

- SETTINGS (from board.env): "<name>=<number> ...", the default values of the settings in the setup screen
- add the drivers for USB network adapters, and the one that connects all devices at the start when it is missing
- use an OpenSSL with elliptic curves, for certificates with ECDSA: see ml-dsa.py
- NETWORK_DRIVER (from board.env): the driver in builder/network for the Ethernet port of the board
"""
import os
import re
import sys

USB_NETWORK = [f"MdeModulePkg/Bus/Usb/UsbNetwork/{n}/{n}.inf" for n in ("NetworkCommon", "UsbCdcEcm", "UsbCdcNcm", "UsbRndis")]
BOOT_POLICY = "MdeModulePkg/Universal/BootManagerPolicyDxe/BootManagerPolicyDxe.inf"
OPENSSL = "CryptoPkg/Library/OpensslLib/OpensslLib"
USB_STORAGE = "  INF MdeModulePkg/Bus/Usb/UsbMassStorageDxe/UsbMassStorageDxe.inf\n"


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def write(path, text):
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)


dsc = sys.argv[1]
fdf = re.sub(r"\.dsc$", ".fdf", dsc)

text = read(dsc)
drivers = USB_NETWORK + ([] if BOOT_POLICY in text else [BOOT_POLICY])
if name := os.environ.get("NETWORK_DRIVER"):
    drivers.append(f"Platform/RaspberryPi/Network/{name}/{name}.inf")
for setting in os.environ.get("SETTINGS", "").split():
    name, value = setting.split("=")
    # <token>|L"<name>"|<guid>|<offset>|<default>; one line leaves out the space for the offset
    text, count = re.subn(rf'^(\s*\S+\|L"{re.escape(name)}"\|.*\|)\w+[ \t]*$', rf"\g<1>{int(value, 0)}", text, flags=re.M)
    if count != 1:
        sys.exit(f"{dsc}: setting {name} found {count} times")
    print(f"setting {name} = {value}")
if text.count(f"OpensslLib|{OPENSSL}.inf") != 1:
    sys.exit(f"{dsc}: no place for OpenSSL")
lite = "Lite" if os.path.exists(f"edk2/{OPENSSL}FullLite.inf") else ""
text = text.replace(f"{OPENSSL}.inf", f"{OPENSSL}Full{lite}.inf")
text += "\n[Components.common]\n" + "".join(f"  {inf}\n" for inf in drivers)
write(dsc, text)

text = read(fdf)
if text.count(USB_STORAGE) != 1:
    sys.exit(f"{fdf}: no place for the drivers")
write(fdf, text.replace(USB_STORAGE, USB_STORAGE + "".join(f"  INF {inf}\n" for inf in drivers)))
