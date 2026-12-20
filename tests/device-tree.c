// Test builder/devicetree/Rp1Ethernet.c on the computer that builds the firmware, with a real device tree.
// SPDX-License-Identifier: BSD-2-Clause-Patent
// Usage: device-tree <in.dtb> <out.dtb>. tests/device-tree.sh starts it.
#include <libfdt.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// --- the part of EDK2 that the file uses
typedef uint8_t UINT8; typedef uint32_t UINT32; typedef int32_t INT32; typedef uint64_t EFI_STATUS; typedef void VOID;
#define CONST const
#define IN
#define OUT
enum { EFI_SUCCESS, EFI_NOT_FOUND, EFI_OUT_OF_RESOURCES };
#define CopyMem memcpy
#define FdtPathOffset fdt_path_offset
#define FdtGetProp fdt_getprop
#define FdtSetProp fdt_setprop
#define FdtFirstSubnode fdt_first_subnode
#include "Rp1Ethernet.c"

int main(int argc, char **argv) {
  static char in[256 * 1024], fdt[256 * 1024];
  const uint8_t mac[] = {2, 0, 0, 0, 0, 0x2a};
  FILE *f;
  if (argc != 3 || !(f = fopen(argv[1], "rb"))) return 2;
  size_t size = fread(in, 1, sizeof in, f);
  fclose(f);
  // as much room as FdtDxe.c gives it, and the MAC address that the boot loader would have filled in
  if (fdt_open_into(in, fdt, size + 8192)) return 3;
  if (fdt_setprop(fdt, fdt_path_offset(fdt, "ethernet0"), "local-mac-address", mac, 6)) return 4;
  if (SyncRp1Ethernet(fdt) != EFI_SUCCESS) return 5;
  if (!(f = fopen(argv[2], "wb"))) return 2;
  return fwrite(fdt, 1, fdt_totalsize(fdt), f) == fdt_totalsize(fdt) && !fclose(f) ? 0 : 2;
}
