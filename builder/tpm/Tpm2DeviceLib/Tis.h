/** @file
  How Tis.c reaches the registers of the TPM: Spi.c on a Raspberry Pi 3 and 4, Rp1Spi.c on a 5, Mmio.c in the emulator.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#pragma once

#include <Uefi.h>

#define TIS_MAX_TRANSFER  64

// Called once, before the first transfer. An error means that there is no TPM.
EFI_STATUS
TisOpen (
  VOID
  );

// Read or write 1 to TIS_MAX_TRANSFER bytes at a register of locality 0
EFI_STATUS
TisTransfer (
  IN     BOOLEAN  Read,
  IN     UINT16   Register,
  IN OUT UINT8    *Data,
  IN     UINTN    Size
  );
