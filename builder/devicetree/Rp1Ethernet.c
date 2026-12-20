/** @file
 *
 *  Fill in the Ethernet port in the node for the standard Linux kernel (rp1-nexus.dts): the MAC address and the address
 *  of the PHY, from the node of Raspberry Pi. Their boot loader only knows that one.
 *
 *  SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 **/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/FdtLib.h>

#define RPI_PORT    "/axi/pcie@1000120000/rp1/ethernet@100000"
#define NEXUS_PORT  "/axi/pcie@1000120000/pci@0,0/rp1_nexus@0,0/pci-ep-bus@1/ethernet@40100000"
#define NEXUS_PHY   NEXUS_PORT "/mdio/ethernet-phy@1"

EFI_STATUS
SyncRp1Ethernet (
  IN OUT VOID  *Fdt
  )
{
  CONST VOID  *Property;
  UINT8       Mac[6];
  UINT32      Phy;
  INT32       Size;
  INT32       Node;

  Node = FdtPathOffset (Fdt, RPI_PORT);
  if ((Node < 0) || (FdtPathOffset (Fdt, NEXUS_PHY) < 0)) {
    return EFI_NOT_FOUND;
  }

  Property = FdtGetProp (Fdt, Node, "local-mac-address", &Size);
  if ((Property == NULL) || (Size != sizeof (Mac))) {
    return EFI_NOT_FOUND;
  }

  CopyMem (Mac, Property, sizeof (Mac));

  Property = FdtGetProp (Fdt, FdtFirstSubnode (Fdt, Node), "reg", &Size);
  if ((Property == NULL) || (Size != sizeof (Phy))) {
    return EFI_NOT_FOUND;
  }

  CopyMem (&Phy, Property, sizeof (Phy));

  //
  // The aliases give the port its name in Linux: end0 in the standard kernel, end1 in that of Raspberry Pi
  //
  if ((FdtSetProp (Fdt, FdtPathOffset (Fdt, NEXUS_PORT), "local-mac-address", Mac, sizeof (Mac)) != 0) ||
      (FdtSetProp (Fdt, FdtPathOffset (Fdt, NEXUS_PHY), "reg", &Phy, sizeof (Phy)) != 0) ||
      (FdtSetProp (Fdt, FdtPathOffset (Fdt, "/aliases"), "ethernet0", NEXUS_PORT, sizeof (NEXUS_PORT)) != 0) ||
      (FdtSetProp (Fdt, FdtPathOffset (Fdt, "/aliases"), "ethernet1", RPI_PORT, sizeof (RPI_PORT)) != 0))
  {
    return EFI_OUT_OF_RESOURCES;
  }

  return EFI_SUCCESS;
}
