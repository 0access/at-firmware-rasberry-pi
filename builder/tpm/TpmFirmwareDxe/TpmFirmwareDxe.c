/** @file
  What EDK2 does with the TPM in the PEI phase, which the Raspberry Pi does not have:
  - measure this firmware in PCR 0
  - turn off the platform hierarchy of the TPM, before any program from outside the firmware starts

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <PiDxe.h>
#include <IndustryStandard/UefiTcgPlatform.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/HobLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#include <Library/Tpm2CommandLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/Tcg2Protocol.h>

// Measure Data in PCR 0, and put Info in the event log
STATIC
EFI_STATUS
Measure (
  IN EFI_TCG2_PROTOCOL  *Tcg2,
  IN UINT32             Type,
  IN VOID               *Data,
  IN UINT64             Size,
  IN VOID               *Info,
  IN UINT32             InfoSize
  )
{
  EFI_STATUS       Status;
  EFI_TCG2_EVENT   *Event;
  UINT32           EventSize;

  EventSize = OFFSET_OF (EFI_TCG2_EVENT, Event) + InfoSize;
  Event     = AllocateZeroPool (EventSize);
  if (Event == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Event->Size                 = EventSize;
  Event->Header.HeaderSize    = sizeof (EFI_TCG2_EVENT_HEADER);
  Event->Header.HeaderVersion = EFI_TCG2_EVENT_HEADER_VERSION;
  Event->Header.PCRIndex      = 0;
  Event->Header.EventType     = Type;
  CopyMem (Event->Event, Info, InfoSize);
  Status = Tcg2->HashLogExtendEvent (Tcg2, 0, (EFI_PHYSICAL_ADDRESS)(UINTN)Data, Size, Event);
  FreePool (Event);
  DEBUG ((DEBUG_INFO, "TPM: measured 0x%lx bytes at 0x%p: %r\n", Size, Data, Status));
  return Status;
}

STATIC
VOID
EFIAPI
OnEndOfDxe (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  EFI_STATUS  Status;

  Status = Tpm2HierarchyControl (TPM_RH_PLATFORM, NULL, TPM_RH_PLATFORM, NO);
  DEBUG ((DEBUG_INFO, "TPM: platform hierarchy off: %r\n", Status));
  gBS->CloseEvent (Event);
}

EFI_STATUS
EFIAPI
TpmFirmwareEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                  Status;
  EFI_TCG2_PROTOCOL           *Tcg2;
  EFI_PEI_HOB_POINTERS        Hob;
  EFI_PLATFORM_FIRMWARE_BLOB  Blob;
  CHAR16                      *Version;
  EFI_EVENT                   Event;

  Status = gBS->LocateProtocol (&gEfiTcg2ProtocolGuid, NULL, (VOID **)&Tcg2);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Version = (CHAR16 *)PcdGetPtr (PcdFirmwareVersionString);
  Measure (Tcg2, EV_S_CRTM_VERSION, Version, StrSize (Version), Version, (UINT32)StrSize (Version));

  // The volumes with the drivers, as they were unpacked to memory. The packed firmware itself has data that changes while it runs.
  for (Hob.Raw = GetFirstHob (EFI_HOB_TYPE_FV); Hob.Raw != NULL; Hob.Raw = GetNextHob (EFI_HOB_TYPE_FV, GET_NEXT_HOB (Hob))) {
    Blob.BlobBase   = Hob.FirmwareVolume->BaseAddress;
    Blob.BlobLength = Hob.FirmwareVolume->Length;
    if (Blob.BlobBase - FixedPcdGet64 (PcdFdBaseAddress) < FixedPcdGet32 (PcdFdSize)) {
      continue;
    }

    Measure (Tcg2, EV_EFI_PLATFORM_FIRMWARE_BLOB, (VOID *)(UINTN)Blob.BlobBase, Blob.BlobLength, &Blob, sizeof (Blob));
  }

  return gBS->CreateEventEx (EVT_NOTIFY_SIGNAL, TPL_CALLBACK, OnEndOfDxe, NULL, &gEfiEndOfDxeEventGroupGuid, &Event);
}
