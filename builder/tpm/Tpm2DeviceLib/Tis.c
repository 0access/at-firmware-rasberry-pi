/** @file
  Tpm2DeviceLib for a TPM 2.0 with the FIFO interface (TCG PC Client Platform TPM Profile), through TisTransfer().

  The Raspberry Pi has no PEI phase, where EDK2 normally starts the TPM. So Tpm2RequestUseTpm() does that here.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/PcdLib.h>
#include <Library/TimerLib.h>
#include <Library/Tpm2DeviceLib.h>

#include "Tis.h"

#define TIS_ACCESS   0x0000
#define TIS_STS      0x0018
#define TIS_FIFO     0x0024
#define TIS_DID_VID  0x0F00

#define ACCESS_VALID    BIT7
#define ACCESS_ACTIVE   BIT5
#define ACCESS_REQUEST  BIT1

#define STS_VALID   BIT7
#define STS_READY   BIT6
#define STS_GO      BIT5
#define STS_DATA    BIT4
#define STS_EXPECT  BIT3

// Microseconds. The longest commands make an RSA key.
#define POLL_INTERVAL    100
#define TIMEOUT_DETECT   200000
#define TIMEOUT_SHORT    2000000
#define TIMEOUT_COMMAND  120000000

#define HEADER_SIZE        10
#define RC_INITIALIZE      0x100

STATIC BOOLEAN  mStarted = FALSE;

// Wait until the bits of Mask in an 8-bit register have the value Value
STATIC
EFI_STATUS
WaitFor (
  IN UINT16  Register,
  IN UINT8   Mask,
  IN UINT8   Value,
  IN UINTN   Timeout
  )
{
  EFI_STATUS  Status;
  UINT8       Data;
  UINTN       Time;

  for (Time = 0; ; Time += POLL_INTERVAL) {
    Status = TisTransfer (TRUE, Register, &Data, 1);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    if ((Data & Mask) == Value) {
      return EFI_SUCCESS;
    }

    if (Time >= Timeout) {
      return EFI_TIMEOUT;
    }

    MicroSecondDelay (POLL_INTERVAL);
  }
}

STATIC
EFI_STATUS
WriteStatus (
  IN UINT8  Value
  )
{
  return TisTransfer (FALSE, TIS_STS, &Value, 1);
}

// Move Size bytes through the FIFO, in the portions that the TPM allows
STATIC
EFI_STATUS
MoveFifo (
  IN     BOOLEAN  Read,
  IN OUT UINT8    *Data,
  IN     UINTN    Size
  )
{
  EFI_STATUS  Status;
  UINT8       Burst[2];
  UINTN       Count;
  UINTN       Time;

  Time = 0;
  while (Size > 0) {
    Status = TisTransfer (TRUE, TIS_STS + 1, Burst, sizeof (Burst));
    if (EFI_ERROR (Status)) {
      return Status;
    }

    Count = MIN (MIN ((UINTN)(Burst[0] | (Burst[1] << 8)), Size), TIS_MAX_TRANSFER);
    if (Count == 0) {
      if (Time >= TIMEOUT_SHORT) {
        return EFI_TIMEOUT;
      }

      MicroSecondDelay (POLL_INTERVAL);
      Time += POLL_INTERVAL;
      continue;
    }

    Status = TisTransfer (Read, TIS_FIFO, Data, Count);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    Data += Count;
    Size -= Count;
    Time  = 0;
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
Command (
  IN     UINT8   *Input,
  IN     UINT32  InputSize,
  OUT    UINT8   *Output,
  IN OUT UINT32  *OutputSize
  )
{
  EFI_STATUS  Status;
  UINT32      Size;

  if (InputSize < HEADER_SIZE) {
    return EFI_INVALID_PARAMETER;
  }

  if (*OutputSize < HEADER_SIZE) {
    return EFI_BUFFER_TOO_SMALL;
  }

  // The first "ready" may only stop an earlier command
  Status = WriteStatus (STS_READY);
  if (!EFI_ERROR (Status)) {
    Status = WaitFor (TIS_STS, STS_READY, STS_READY, TIMEOUT_SHORT / 4);
    if (Status == EFI_TIMEOUT) {
      Status = WriteStatus (STS_READY);
      if (!EFI_ERROR (Status)) {
        Status = WaitFor (TIS_STS, STS_READY, STS_READY, TIMEOUT_SHORT);
      }
    }
  }

  // All but the last byte: the TPM has to ask for more. After the last one it must not.
  if (!EFI_ERROR (Status)) {
    Status = MoveFifo (FALSE, Input, InputSize - 1);
  }

  if (!EFI_ERROR (Status)) {
    Status = WaitFor (TIS_STS, STS_VALID | STS_EXPECT, STS_VALID | STS_EXPECT, TIMEOUT_SHORT);
  }

  if (!EFI_ERROR (Status)) {
    Status = MoveFifo (FALSE, Input + InputSize - 1, 1);
  }

  if (!EFI_ERROR (Status)) {
    Status = WaitFor (TIS_STS, STS_VALID | STS_EXPECT, STS_VALID, TIMEOUT_SHORT);
  }

  if (!EFI_ERROR (Status)) {
    Status = WriteStatus (STS_GO);
  }

  if (!EFI_ERROR (Status)) {
    Status = WaitFor (TIS_STS, STS_VALID | STS_DATA, STS_VALID | STS_DATA, TIMEOUT_COMMAND);
  }

  if (!EFI_ERROR (Status)) {
    Status = MoveFifo (TRUE, Output, HEADER_SIZE);
  }

  if (!EFI_ERROR (Status)) {
    Size = SwapBytes32 (ReadUnaligned32 ((UINT32 *)(Output + 2)));
    if (Size < HEADER_SIZE) {
      Status = EFI_DEVICE_ERROR;
    } else if (Size > *OutputSize) {
      Status = EFI_BUFFER_TOO_SMALL;
    } else {
      *OutputSize = Size;
      Status      = MoveFifo (TRUE, Output + HEADER_SIZE, Size - HEADER_SIZE);
    }
  }

  if (!EFI_ERROR (Status)) {
    Status = WaitFor (TIS_STS, STS_VALID | STS_DATA, STS_VALID, TIMEOUT_SHORT);
  }

  // Also after an error: drop what is left
  WriteStatus (STS_READY);
  return Status;
}

EFI_STATUS
EFIAPI
Tpm2SubmitCommand (
  IN UINT32      InputParameterBlockSize,
  IN UINT8       *InputParameterBlock,
  IN OUT UINT32  *OutputParameterBlockSize,
  IN UINT8       *OutputParameterBlock
  )
{
  EFI_STATUS  Status;

  if (!mStarted) {
    return EFI_NOT_FOUND;
  }

  Status = Command (InputParameterBlock, InputParameterBlockSize, OutputParameterBlock, OutputParameterBlockSize);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "TPM: command failed: %r\n", Status));
    return (Status == EFI_BUFFER_TOO_SMALL) ? Status : EFI_DEVICE_ERROR;
  }

  return EFI_SUCCESS;
}

// Tell the hash library of EDK2 which algorithms the TPM uses for its PCRs. It must get all of those, and refuses others.
STATIC
EFI_STATUS
FindHashes (
  VOID
  )
{
  // TPM2_GetCapability(TPM_CAP_PCRS)
  STATIC UINT8  GetPcrs[] = { 0x80, 0x01, 0, 0, 0, 22, 0, 0, 0x01, 0x7A, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0, 1 };

  EFI_STATUS  Status;
  UINT8       Response[256];
  UINT32      Size;
  UINT32      Count;
  UINT32      Offset;
  UINT32      Mask;
  UINT8       Used;
  UINT8       Index;
  UINT16      Algorithm;

  Size   = sizeof (Response);
  Status = Command (GetPcrs, sizeof (GetPcrs), Response, &Size);
  if (EFI_ERROR (Status) || (ReadUnaligned32 ((UINT32 *)(Response + 6)) != 0) || (Size < 19)) {
    return EFI_DEVICE_ERROR;
  }

  // Per algorithm: its number (2 bytes), the size of the bitmap (1 byte), and the bitmap with the PCRs that use it
  Mask   = 0;
  Offset = 19;
  for (Count = SwapBytes32 (ReadUnaligned32 ((UINT32 *)(Response + 15))); Count > 0; Count--) {
    if ((Offset + 3 > Size) || (Offset + 3 + Response[Offset + 2] > Size)) {
      return EFI_DEVICE_ERROR;
    }

    Algorithm = (UINT16)((Response[Offset] << 8) | Response[Offset + 1]);
    Used      = 0;
    for (Index = 0; Index < Response[Offset + 2]; Index++) {
      Used |= Response[Offset + 3 + Index];
    }

    if (Used != 0) {
      switch (Algorithm) {
        case 0x0004: Mask |= BIT0;
          break;                  // SHA-1
        case 0x000B: Mask |= BIT1;
          break;                  // SHA-256
        case 0x000C: Mask |= BIT2;
          break;                  // SHA-384
        case 0x000D: Mask |= BIT3;
          break;                  // SHA-512
        default:
          DEBUG ((DEBUG_WARN, "TPM: no support for hash algorithm %x\n", Algorithm));
      }
    }

    Offset += 3 + Response[Offset + 2];
  }

  DEBUG ((DEBUG_INFO, "TPM: hash algorithms %x\n", Mask));
  return ((Mask == 0) || EFI_ERROR (PcdSet32S (PcdTpm2HashMask, Mask))) ? EFI_DEVICE_ERROR : EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Tpm2RequestUseTpm (
  VOID
  )
{
  // TPM2_Startup(TPM_SU_CLEAR) and TPM2_SelfTest(YES)
  STATIC UINT8  Startup[]  = { 0x80, 0x01, 0, 0, 0, 12, 0, 0, 0x01, 0x44, 0, 0 };
  STATIC UINT8  SelfTest[] = { 0x80, 0x01, 0, 0, 0, 11, 0, 0, 0x01, 0x43, 1 };

  EFI_STATUS  Status;
  UINT8       Data;
  UINT8       Response[64];
  UINT32      Size;
  UINT32      Code;
  UINT32      Id;
  UINTN       Time;

  if (mStarted) {
    return EFI_SUCCESS;
  }

  Status = TisOpen ();
  if (EFI_ERROR (Status)) {
    return EFI_NOT_FOUND;
  }

  // Without a TPM the line stays high or low. The chip may still be starting, so try for a moment.
  for (Time = 0; ; Time += 10000) {
    Status = TisTransfer (TRUE, TIS_DID_VID, (UINT8 *)&Id, sizeof (Id));
    if (!EFI_ERROR (Status) && (Id != 0) && (Id != MAX_UINT32)) {
      break;
    }

    if (Time >= TIMEOUT_DETECT) {
      DEBUG ((DEBUG_WARN, "TPM: not found\n"));
      return EFI_NOT_FOUND;
    }

    MicroSecondDelay (10000);
  }

  DEBUG ((DEBUG_INFO, "TPM: found %08x\n", Id));

  Data   = ACCESS_REQUEST;
  Status = WaitFor (TIS_ACCESS, ACCESS_VALID, ACCESS_VALID, TIMEOUT_SHORT);
  if (!EFI_ERROR (Status)) {
    Status = TisTransfer (FALSE, TIS_ACCESS, &Data, 1);
  }

  if (!EFI_ERROR (Status)) {
    Status = WaitFor (TIS_ACCESS, ACCESS_VALID | ACCESS_ACTIVE, ACCESS_VALID | ACCESS_ACTIVE, TIMEOUT_SHORT);
  }

  if (!EFI_ERROR (Status)) {
    Size   = sizeof (Response);
    Status = Command (Startup, sizeof (Startup), Response, &Size);
  }

  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "TPM: cannot start: %r\n", Status));
    return EFI_DEVICE_ERROR;
  }

  Code = SwapBytes32 (ReadUnaligned32 ((UINT32 *)(Response + 6)));
  if (Code == RC_INITIALIZE) {
    // The TPM did not get a reset with the board: the PCRs still have the values of the previous start
    DEBUG ((DEBUG_WARN, "TPM: was already started, the measurements continue from the previous start\n"));
  } else if (Code != 0) {
    DEBUG ((DEBUG_ERROR, "TPM: startup returned %x\n", Code));
    return EFI_DEVICE_ERROR;
  }

  Size   = sizeof (Response);
  Status = Command (SelfTest, sizeof (SelfTest), Response, &Size);
  if (EFI_ERROR (Status) || (ReadUnaligned32 ((UINT32 *)(Response + 6)) != 0)) {
    DEBUG ((DEBUG_ERROR, "TPM: self test failed\n"));
    return EFI_DEVICE_ERROR;
  }

  Status = FindHashes ();
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "TPM: no usable PCRs\n"));
    return EFI_DEVICE_ERROR;
  }

  mStarted = TRUE;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Tpm2RegisterTpm2DeviceLib (
  IN TPM2_DEVICE_INTERFACE  *Tpm2Device
  )
{
  return EFI_UNSUPPORTED;
}
