/** @file
  The TPM on SPI bus 0 of a Raspberry Pi 3 and 4, at chip select 1: the same place as in dtoverlay=tpm-slb9670. The Compute Blade
  has an Infineon SLB9670 there.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <IndustryStandard/Bcm2836.h>
#include <IndustryStandard/Bcm2836Gpio.h>
#include <Library/GpioLib.h>
#include <Library/IoLib.h>
#include <Library/TimerLib.h>

#include "Tis.h"

#define SPI_CS    (BCM2836_SPI0_BASE_ADDRESS + 0x00)
#define SPI_FIFO  (BCM2836_SPI0_BASE_ADDRESS + 0x04)
#define SPI_CLK   (BCM2836_SPI0_BASE_ADDRESS + 0x08)

#define CS_CHIP_1    BIT0
#define CS_CLEAR     (BIT4 | BIT5)
#define CS_TRANSFER  BIT7
#define CS_DONE      BIT16
#define CS_RX_DATA   BIT17

// 2 to 8 MHz, as the core clock is 200 to 500 MHz. The TPM can do 43 MHz.
#define CLOCK_DIVIDER  64

// GPIO 7 is chip select 1, 8 is chip select 0, 9 to 11 are MISO, MOSI and the clock
#define FIRST_PIN  7
#define LAST_PIN   11

#define TIMEOUT          10000  // microseconds
#define MAX_WAIT_STATES  10000  // bytes
#define TPM_ADDRESS      0xD4   // registers are at 0xD4xxxx

// Send one byte and receive one at the same time
STATIC
EFI_STATUS
Exchange (
  IN  UINT8  Out,
  OUT UINT8  *In
  )
{
  UINTN  Time;

  MmioWrite32 (SPI_FIFO, Out);
  for (Time = 0; (MmioRead32 (SPI_CS) & (CS_DONE | CS_RX_DATA)) != (CS_DONE | CS_RX_DATA); Time++) {
    if (Time >= TIMEOUT) {
      return EFI_TIMEOUT;
    }

    MicroSecondDelay (1);
  }

  *In = (UINT8)MmioRead32 (SPI_FIFO);
  return EFI_SUCCESS;
}

EFI_STATUS
TisOpen (
  VOID
  )
{
  UINTN  Pin;

  for (Pin = FIRST_PIN; Pin <= LAST_PIN; Pin++) {
    GpioPinFuncSet (Pin, GPIO_FSEL_ALT0);
  }

  MmioWrite32 (SPI_CS, CS_CLEAR | CS_CHIP_1);
  MmioWrite32 (SPI_CLK, CLOCK_DIVIDER);
  return EFI_SUCCESS;
}

EFI_STATUS
TisTransfer (
  IN     BOOLEAN  Read,
  IN     UINT16   Register,
  IN OUT UINT8    *Data,
  IN     UINTN    Size
  )
{
  EFI_STATUS  Status;
  UINT8       Header[4];
  UINT8       In;
  UINTN       Index;

  if ((Size == 0) || (Size > TIS_MAX_TRANSFER)) {
    return EFI_INVALID_PARAMETER;
  }

  Header[0] = (UINT8)((Read ? BIT7 : 0) | (Size - 1));
  Header[1] = TPM_ADDRESS;
  Header[2] = (UINT8)(Register >> 8);
  Header[3] = (UINT8)Register;

  // The chip select stays active until the end of the transfer
  MmioWrite32 (SPI_CS, CS_CLEAR | CS_CHIP_1);
  MmioWrite32 (SPI_CS, CS_TRANSFER | CS_CHIP_1);

  In     = 0;
  Status = EFI_SUCCESS;
  for (Index = 0; !EFI_ERROR (Status) && (Index < sizeof (Header)); Index++) {
    Status = Exchange (Header[Index], &In);
  }

  // The TPM sends 0 in the last bit until it is ready for the data
  for (Index = 0; !EFI_ERROR (Status) && ((In & BIT0) == 0); Index++) {
    Status = (Index < MAX_WAIT_STATES) ? Exchange (0, &In) : EFI_TIMEOUT;
  }

  for (Index = 0; !EFI_ERROR (Status) && (Index < Size); Index++) {
    Status = Exchange (Read ? 0 : Data[Index], &In);
    if (Read) {
      Data[Index] = In;
    }
  }

  MmioWrite32 (SPI_CS, CS_CLEAR | CS_CHIP_1);
  return Status;
}
