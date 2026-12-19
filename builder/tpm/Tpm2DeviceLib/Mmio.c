/** @file
  The TPM of the emulator, for tests/tpm.sh: QEMU puts its registers in memory, if it has one.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <PiDxe.h>
#include <Guid/FdtHob.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/HobLib.h>
#include <Library/IoLib.h>

#include "Tis.h"

#define TPM_BASE  0x0C000000   // the first device on the platform bus of the "virt" machine
#define TPM_SIZE  0x5000

EFI_STATUS
TisOpen (
  VOID
  )
{
  STATIC CONST CHAR8  Name[] = "tcg,tpm-tis-mmio";
  VOID                *Hob;
  UINT8               *Fdt;
  UINT32              Size;
  UINT32              Index;
  EFI_STATUS          Status;

  Hob = GetFirstGuidHob (&gFdtHobGuid);
  if (Hob == NULL) {
    return EFI_NOT_FOUND;
  }

  Fdt  = (UINT8 *)(UINTN)*(UINT64 *)GET_GUID_HOB_DATA (Hob);
  Size = SwapBytes32 (ReadUnaligned32 ((UINT32 *)(Fdt + 4)));
  for (Index = 0; Index + sizeof (Name) <= Size; Index++) {
    if (CompareMem (Fdt + Index, Name, sizeof (Name)) == 0) {
      // The firmware of QEMU does not map this address by itself
      Status = gDS->AddMemorySpace (EfiGcdMemoryTypeMemoryMappedIo, TPM_BASE, TPM_SIZE, EFI_MEMORY_UC);
      if (!EFI_ERROR (Status)) {
        Status = gDS->SetMemorySpaceAttributes (TPM_BASE, TPM_SIZE, EFI_MEMORY_UC);
      }

      return Status;
    }
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
TisTransfer (
  IN     BOOLEAN  Read,
  IN     UINT16   Register,
  IN OUT UINT8    *Data,
  IN     UINTN    Size
  )
{
  UINTN  Index;
  UINTN  Address;

  for (Index = 0; Index < Size; Index++) {
    // every byte of the data goes to the same register
    Address = TPM_BASE + Register + ((Register == 0x24) ? 0 : Index);
    if (Read) {
      Data[Index] = MmioRead8 (Address);
    } else {
      MmioWrite8 (Address, Data[Index]);
    }
  }

  return EFI_SUCCESS;
}
