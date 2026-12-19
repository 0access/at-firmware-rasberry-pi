/** @file
  For the test only: the first Ethernet controller of the board xlnx-versal-virt of QEMU. It is the same kind of controller.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <PiDxe.h>
#include <Library/DxeServicesTableLib.h>

#include "Gem.h"

#define VERSAL_GEM0  0xFF0C0000

#pragma pack (1)
typedef struct {
  VENDOR_DEVICE_PATH          Vendor;
  EFI_DEVICE_PATH_PROTOCOL    End;
} VERSAL_DEVICE_PATH;
#pragma pack ()

STATIC EFI_GUID  mVersalGuid = { 0x1d6f3c52, 0x8a0b, 0x4f0e, { 0x9b, 0x3e, 0x54, 0x0c, 0x77, 0x1a, 0xe2, 0x90 } };

STATIC VERSAL_DEVICE_PATH  mDevicePath = {
  {
    { HARDWARE_DEVICE_PATH, HW_VENDOR_DP, { sizeof (VENDOR_DEVICE_PATH), 0 } },
    { 0x1d6f3c52, 0x8a0b, 0x4f0e, { 0x9b, 0x3e, 0x54, 0x0c, 0x77, 0x1a, 0xe2, 0x90 } }
  },
  { END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE, { sizeof (EFI_DEVICE_PATH_PROTOCOL), 0 } }
};

EFI_GUID  *gGemParentProtocol = &mVersalGuid;

EFI_STATUS
GemPlatformEntry (
  VOID
  )
{
  EFI_STATUS  Status;
  EFI_HANDLE  Handle;

  Status = gDS->AddMemorySpace (EfiGcdMemoryTypeMemoryMappedIo, VERSAL_GEM0, EFI_PAGE_SIZE, EFI_MEMORY_UC);
  if (!EFI_ERROR (Status)) {
    Status = gDS->SetMemorySpaceAttributes (VERSAL_GEM0, EFI_PAGE_SIZE, EFI_MEMORY_UC);
  }

  if (EFI_ERROR (Status)) {
    return Status;
  }

  Handle = NULL;
  return gBS->InstallMultipleProtocolInterfaces (
                &Handle,
                &gEfiDevicePathProtocolGuid,
                &mDevicePath,
                &mVersalGuid,
                NULL,
                NULL
                );
}

EFI_STATUS
GemPlatformStart (
  IN  EFI_HANDLE    Controller,
  IN  VOID          *Parent,
  OUT GEM_PLATFORM  *Platform
  )
{
  EFI_STATUS  Status;

  // QEMU puts the MAC address in the controller
  Platform->Base = VERSAL_GEM0;
  WriteUnaligned32 ((UINT32 *)&Platform->Mac.Addr[0], MmioRead32 (VERSAL_GEM0 + 0x88));
  WriteUnaligned16 ((UINT16 *)&Platform->Mac.Addr[4], (UINT16)MmioRead32 (VERSAL_GEM0 + 0x8C));

  Platform->DeviceAddress = MAX_UINT32;
  Status                  = gBS->AllocatePages (
                                   AllocateMaxAddress,
                                   EfiBootServicesData,
                                   EFI_SIZE_TO_PAGES (sizeof (GEM_MEMORY)),
                                   &Platform->DeviceAddress
                                   );
  if (!EFI_ERROR (Status)) {
    Platform->Memory = (VOID *)(UINTN)Platform->DeviceAddress;
    ZeroMem (Platform->Memory, sizeof (GEM_MEMORY));
  }

  return Status;
}

VOID
GemPlatformStop (
  IN GEM_PLATFORM  *Platform
  )
{
  gBS->FreePages (Platform->DeviceAddress, EFI_SIZE_TO_PAGES (sizeof (GEM_MEMORY)));
}
