/** @file
  The Ethernet controller of the Raspberry Pi 5: a Cadence GEM in the RP1 chip, with a Broadcom PHY.

    Gem.c     the controller and the PHY
    Snp.c     the network interface for UEFI
    Rp1.c     what is special about the RP1: clocks, the reset of the PHY and memory for DMA
    Versal.c  the same for the emulated board of the test, which has the same controller

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef GEM_H_
#define GEM_H_

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/AdapterInformation.h>
#include <Protocol/DevicePath.h>
#include <Protocol/PciIo.h>
#include <Protocol/SimpleNetwork.h>

#define RX_COUNT     256
#define TX_COUNT     16
#define BUFFER_SIZE  2048
#define HEADER_SIZE  14
#define MAX_FRAME    1518   // with a VLAN tag, without the checksum

// Memory that the controller reads and writes as well. The size of the rings is a multiple of the size of a buffer.
typedef struct {
  UINT32    Address;
  UINT32    Status;
  UINT32    AddressHigh;
  UINT32    Reserved;
} GEM_DESCRIPTOR;

typedef struct {
  GEM_DESCRIPTOR    Rx[RX_COUNT];
  GEM_DESCRIPTOR    Tx[TX_COUNT];
  GEM_DESCRIPTOR    Unused[BUFFER_SIZE / sizeof (GEM_DESCRIPTOR) - TX_COUNT];
  UINT8             RxBuffer[RX_COUNT][BUFFER_SIZE];
  UINT8             TxBuffer[TX_COUNT][BUFFER_SIZE];
} GEM_MEMORY;

// Filled by the platform
typedef struct {
  UINTN                   Base;             // registers
  UINT32                  AxiPipeline;      // 0: keep what the controller has
  BOOLEAN                 PhyClockDelay;    // the PHY has to delay the clocks of both directions (rgmii-id)
  EFI_MAC_ADDRESS         Mac;
  GEM_MEMORY              *Memory;
  EFI_PHYSICAL_ADDRESS    DeviceAddress;    // of Memory, as the controller sees it
  EFI_PCI_IO_PROTOCOL     *PciIo;
  VOID                    *Mapping;
} GEM_PLATFORM;

typedef struct {
  UINT32                              Signature;
  GEM_PLATFORM                        Platform;
  EFI_HANDLE                          Child;
  EFI_DEVICE_PATH_PROTOCOL            *DevicePath;
  EFI_SIMPLE_NETWORK_PROTOCOL         Snp;
  EFI_SIMPLE_NETWORK_MODE             Mode;
  EFI_ADAPTER_INFORMATION_PROTOCOL    Information;
  EFI_EVENT                           LinkTimer;
  EFI_EVENT                           ExitEvent;
  UINT32                              PhyAddress;
  UINTN                               LinkChecks;
  UINTN                               RxNext;     // the descriptor of the next frame
  UINTN                               TxNext;     // the next free descriptor
  UINTN                               TxDone;     // the oldest one that the caller does not have back yet
  VOID                                *TxCaller[TX_COUNT];
} GEM;

#define GEM_SIGNATURE         SIGNATURE_32 ('R', 'G', 'E', 'M')
#define GEM_FROM_SNP(x)       CR (x, GEM, Snp, GEM_SIGNATURE)
#define GEM_FROM_INFO(x)      CR (x, GEM, Information, GEM_SIGNATURE)

// The platform. A handle with this protocol has one controller.
extern EFI_GUID  *gGemParentProtocol;

EFI_STATUS
GemPlatformEntry (
  VOID
  );

// Make the controller and the PHY ready for use and fill Platform. Nothing has to be undone when it fails.
EFI_STATUS
GemPlatformStart (
  IN  EFI_HANDLE    Controller,
  IN  VOID          *Parent,
  OUT GEM_PLATFORM  *Platform
  );

VOID
GemPlatformStop (
  IN GEM_PLATFORM  *Platform
  );

// The controller
EFI_STATUS
GemStartPhy (
  IN GEM  *Gem
  );

VOID
GemCheckLink (
  IN GEM  *Gem
  );

VOID
GemSetMac (
  IN GEM              *Gem,
  IN EFI_MAC_ADDRESS  *Mac
  );

VOID
GemSetFilters (
  IN GEM     *Gem,
  IN UINT32  Filters
  );

VOID
GemStart (
  IN GEM  *Gem
  );

VOID
GemStop (
  IN GEM  *Gem
  );

EFI_STATUS
GemSend (
  IN GEM    *Gem,
  IN VOID   *Frame,
  IN UINTN  Size
  );

// The frame buffer that was sent the longest ago, or NULL
VOID *
GemSent (
  IN GEM  *Gem
  );

// The next received frame, or NULL. It stays the next one until GemReceived.
UINT8 *
GemNextFrame (
  IN  GEM    *Gem,
  OUT UINTN  *Size
  );

VOID
GemReceived (
  IN GEM  *Gem
  );

#endif
