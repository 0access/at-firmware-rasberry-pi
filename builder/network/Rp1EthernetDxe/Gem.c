/** @file
  The controller (Cadence GEM) and its PHY. Registers: the Zynq UltraScale+ register reference, and the FreeBSD driver cgem(4).

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "Gem.h"

#define NET_CTRL                 0x000
#define   NET_CTRL_TX_START      BIT9
#define   NET_CTRL_STAT_CLEAR    BIT5
#define   NET_CTRL_MDIO          BIT4
#define   NET_CTRL_TX            BIT3
#define   NET_CTRL_RX            BIT2
#define NET_CFG                  0x004
#define   NET_CFG_BUS_WIDTH(x)   ((x) << 21)
#define   NET_CFG_MDC_DIV_96     (5 << 18)   // 2.1 MHz from the 200 MHz of the RP1. The PHY can do 2.5 MHz at least.
#define   NET_CFG_REMOVE_FCS     BIT17
#define   NET_CFG_1000           BIT10
#define   NET_CFG_1536_BYTES     BIT8
#define   NET_CFG_MULTICAST      BIT6
#define   NET_CFG_NO_BROADCAST   BIT5
#define   NET_CFG_PROMISCUOUS    BIT4
#define   NET_CFG_FULL_DUPLEX    BIT1
#define   NET_CFG_100            BIT0
#define   NET_CFG_SPEED          (NET_CFG_1000 | NET_CFG_FULL_DUPLEX | NET_CFG_100)
#define NET_STATUS               0x008
#define   NET_STATUS_PHY_IDLE    BIT2
#define USER_IO                  0x00C
#define   USER_IO_RGMII          BIT0        // how the PHY is connected
#define DMA_CFG                  0x010
#define   DMA_CFG_64_BIT         BIT30
#define   DMA_CFG_DISCARD        BIT24       // a frame for which there is no buffer
#define   DMA_CFG_RX_SIZE(x)     (((x) / 64) << 16)
#define   DMA_CFG_FULL_MEMORY    (BIT10 | BIT9 | BIT8)
#define   DMA_CFG_BURST_16       BIT4
#define TX_STATUS                0x014
#define   TX_STATUS_ERRORS       (BIT8 | BIT6 | BIT4 | BIT2)
#define   TX_STATUS_BUSY         BIT3
#define RX_RING                  0x018
#define TX_RING                  0x01C
#define RX_STATUS                0x020
#define INT_STATUS               0x024
#define INT_DISABLE              0x02C
#define PHY_ACCESS               0x034
#define   PHY_ACCESS_READ        (BIT30 | (2 << 28) | (2 << 16))
#define   PHY_ACCESS_WRITE       (BIT30 | (1 << 28) | (2 << 16))
#define AXI_PIPELINE             0x054
#define HASH_LOW                 0x080
#define HASH_HIGH                0x084
#define MAC_LOW(i)               (0x088 + 8 * (i))
#define MAC_HIGH(i)              (0x08C + 8 * (i))
#define DESIGN_1                 0x280
#define   DESIGN_1_BUS_WIDTH(x)  (((x) >> 25) & 7)
#define DESIGN_6                 0x294
#define   DESIGN_6_64_BIT        BIT23
#define   DESIGN_6_QUEUES        0xFFFE      // a bit for each queue but the first
#define DESIGN_8                 0x29C
#define   DESIGN_8_TYPE_1(x)     ((x) >> 24)
#define   DESIGN_8_TYPE_2(x)     (((x) >> 16) & 0xFF)
#define TX_QUEUE(i)              (0x440 + 4 * ((i) - 1))
#define RX_QUEUE(i)              ((i) < 8 ? 0x480 + 4 * ((i) - 1) : 0x5C0 + 4 * ((i) - 8))
#define   QUEUE_DISABLE          BIT0
#define TX_RING_HIGH             0x4C8
#define RX_RING_HIGH             0x4D4
#define SCREEN_TYPE_1(i)         (0x500 + 4 * (i))
#define SCREEN_TYPE_2(i)         (0x540 + 4 * (i))

// Descriptors
#define RX_ADDRESS_WRAP   BIT1
#define RX_ADDRESS_USED   BIT0
#define RX_WHOLE_FRAME    (BIT15 | BIT14)
#define RX_LENGTH         0x1FFF
#define TX_USED           BIT31
#define TX_WRAP           BIT30
#define TX_LAST           BIT15

// PHY
#define PHY_CONTROL              0
#define   PHY_CONTROL_RESET      BIT15
#define   PHY_CONTROL_NEGOTIATE  (BIT12 | BIT9)
#define PHY_STATUS               1
#define   PHY_STATUS_NEGOTIATED  BIT5
#define   PHY_STATUS_LINK        BIT2
#define PHY_ID                   2
#define   PHY_ID_BROADCOM        0x600D
#define PHY_ADVERTISE            4
#define   PHY_100_FULL           BIT8
#define   PHY_100_HALF           BIT7
#define   PHY_10_FULL            BIT6
#define   PHY_10_HALF            BIT5
#define   PHY_ADVERTISE_802_3    BIT0
#define PHY_PARTNER              5
#define PHY_GIGABIT              9
#define   PHY_GIGABIT_FULL       BIT9
#define   PHY_GIGABIT_HALF       BIT8
#define PHY_GIGABIT_PARTNER      10
#define   PHY_PARTNER_FULL       BIT11
// Broadcom: registers behind registers
#define BCM_AUX                  0x18
#define   BCM_AUX_MISC_READ      0x7007
#define   BCM_AUX_MISC_WRITE     0x8007
#define   BCM_AUX_MISC_DATA      0x7FF8
#define   BCM_AUX_MISC_RX_DELAY  BIT8
#define BCM_SHADOW               0x1C
#define   BCM_SHADOW_WRITE       BIT15
#define   BCM_SHADOW_CLOCK       (3 << 10)
#define   BCM_SHADOW_DATA        0x03FF
#define   BCM_SHADOW_TX_DELAY    BIT9

#define PHY_NONE           0xFFFF
#define ACCESS_TIMEOUT     1000     // microseconds
#define PHY_TIMEOUT        500      // milliseconds
#define TX_TIMEOUT         10000    // microseconds: a frame takes 1200 at 10 Mbit/s

STATIC
UINT32
Read (
  IN GEM     *Gem,
  IN UINT32  Register
  )
{
  return MmioRead32 (Gem->Platform.Base + Register);
}

STATIC
VOID
Write (
  IN GEM     *Gem,
  IN UINT32  Register,
  IN UINT32  Value
  )
{
  MmioWrite32 (Gem->Platform.Base + Register, Value);
}

STATIC
BOOLEAN
WaitForPhyAccess (
  IN GEM  *Gem
  )
{
  UINTN  Time;

  for (Time = 0; (Read (Gem, NET_STATUS) & NET_STATUS_PHY_IDLE) == 0; Time++) {
    if (Time >= ACCESS_TIMEOUT) {
      return FALSE;
    }

    gBS->Stall (1);
  }

  return TRUE;
}

// Gives PHY_NONE when there is no PHY at the address
STATIC
UINT16
ReadPhy (
  IN GEM     *Gem,
  IN UINT32  Register
  )
{
  if (!WaitForPhyAccess (Gem)) {
    return PHY_NONE;
  }

  Write (Gem, PHY_ACCESS, PHY_ACCESS_READ | (Gem->PhyAddress << 23) | (Register << 18));
  return WaitForPhyAccess (Gem) ? (UINT16)Read (Gem, PHY_ACCESS) : PHY_NONE;
}

STATIC
VOID
WritePhy (
  IN GEM     *Gem,
  IN UINT32  Register,
  IN UINT16  Value
  )
{
  if (WaitForPhyAccess (Gem)) {
    Write (Gem, PHY_ACCESS, PHY_ACCESS_WRITE | (Gem->PhyAddress << 23) | (Register << 18) | Value);
  }
}

// The PHY is at address 1 on a Raspberry Pi 5. 0 comes last, because some PHYs answer to it next to their own address.
STATIC
BOOLEAN
FindPhy (
  IN GEM  *Gem
  )
{
  UINT32  Index;
  UINT16  Id;

  for (Index = 1; Index <= 32; Index++) {
    Gem->PhyAddress = Index % 32;
    Id              = ReadPhy (Gem, PHY_ID);
    if ((Id != 0) && (Id != PHY_NONE)) {
      return TRUE;
    }
  }

  return FALSE;
}

// Reset the PHY and let it agree on a speed with the other end of the cable. That takes some seconds: see GemCheckLink.
EFI_STATUS
GemStartPhy (
  IN GEM  *Gem
  )
{
  UINTN   Time;
  UINT16  Value;

  Write (Gem, INT_DISABLE, MAX_UINT32);
  Write (Gem, NET_CTRL, NET_CTRL_MDIO);
  Write (Gem, USER_IO, USER_IO_RGMII);
  Write (
    Gem,
    NET_CFG,
    NET_CFG_BUS_WIDTH (DESIGN_1_BUS_WIDTH (Read (Gem, DESIGN_1)) >> 1) | NET_CFG_MDC_DIV_96 | NET_CFG_REMOVE_FCS |
    NET_CFG_1536_BYTES | NET_CFG_FULL_DUPLEX
    );

  // It needs some time after the reset by its pin
  for (Time = 0; !FindPhy (Gem); Time += 10) {
    if (Time >= PHY_TIMEOUT) {
      DEBUG ((DEBUG_ERROR, "Gem: no PHY\n"));
      return EFI_DEVICE_ERROR;
    }

    gBS->Stall (10000);
  }

  WritePhy (Gem, PHY_CONTROL, PHY_CONTROL_RESET);
  for (Time = 0; (ReadPhy (Gem, PHY_CONTROL) & PHY_CONTROL_RESET) != 0; Time++) {
    if (Time >= PHY_TIMEOUT) {
      DEBUG ((DEBUG_ERROR, "Gem: the PHY stays in reset\n"));
      return EFI_DEVICE_ERROR;
    }

    gBS->Stall (1000);
  }

  if (Gem->Platform.PhyClockDelay && (ReadPhy (Gem, PHY_ID) == PHY_ID_BROADCOM)) {
    WritePhy (Gem, BCM_AUX, BCM_AUX_MISC_READ);
    Value = ReadPhy (Gem, BCM_AUX) & BCM_AUX_MISC_DATA;
    WritePhy (Gem, BCM_AUX, BCM_AUX_MISC_WRITE | Value | BCM_AUX_MISC_RX_DELAY);
    WritePhy (Gem, BCM_SHADOW, BCM_SHADOW_CLOCK);
    Value = ReadPhy (Gem, BCM_SHADOW) & BCM_SHADOW_DATA;
    WritePhy (Gem, BCM_SHADOW, BCM_SHADOW_WRITE | BCM_SHADOW_CLOCK | Value | BCM_SHADOW_TX_DELAY);
  }

  WritePhy (Gem, PHY_ADVERTISE, PHY_100_FULL | PHY_100_HALF | PHY_10_FULL | PHY_10_HALF | PHY_ADVERTISE_802_3);
  Value = ReadPhy (Gem, PHY_GIGABIT);
  WritePhy (Gem, PHY_GIGABIT, (Value & ~PHY_GIGABIT_HALF) | PHY_GIGABIT_FULL);
  WritePhy (Gem, PHY_CONTROL, PHY_CONTROL_NEGOTIATE);
  return EFI_SUCCESS;
}

// Set Mode.MediaPresent, and the speed that both ends of the cable agreed on
VOID
GemCheckLink (
  IN GEM  *Gem
  )
{
  UINT16  Status;
  UINT16  Common;
  UINT32  Speed;
  UINT32  Config;

  Gem->LinkChecks++;
  Status = ReadPhy (Gem, PHY_STATUS);
  if (  (Status == PHY_NONE)
     || ((Status & (PHY_STATUS_LINK | PHY_STATUS_NEGOTIATED)) != (PHY_STATUS_LINK | PHY_STATUS_NEGOTIATED)))
  {
    // A short loss of the link stays in the register until it is read
    Gem->Mode.MediaPresent = FALSE;
    return;
  }

  if (Gem->Mode.MediaPresent) {
    return;
  }

  Common = ReadPhy (Gem, PHY_ADVERTISE) & ReadPhy (Gem, PHY_PARTNER);
  if (  ((ReadPhy (Gem, PHY_GIGABIT) & PHY_GIGABIT_FULL) != 0)
     && ((ReadPhy (Gem, PHY_GIGABIT_PARTNER) & PHY_PARTNER_FULL) != 0))
  {
    Speed = NET_CFG_1000 | NET_CFG_FULL_DUPLEX;
  } else if ((Common & PHY_100_FULL) != 0) {
    Speed = NET_CFG_100 | NET_CFG_FULL_DUPLEX;
  } else if ((Common & PHY_100_HALF) != 0) {
    Speed = NET_CFG_100;
  } else if ((Common & PHY_10_FULL) != 0) {
    Speed = NET_CFG_FULL_DUPLEX;
  } else {
    Speed = 0;
  }

  Config = Read (Gem, NET_CFG);
  if ((Config & NET_CFG_SPEED) != Speed) {
    Write (Gem, NET_CFG, (Config & ~(UINT32)NET_CFG_SPEED) | Speed);
  }

  Gem->Mode.MediaPresent = TRUE;
  DEBUG ((
    DEBUG_INFO,
    "Gem: link, %d Mbit/s, %a duplex\n",
    (Speed & NET_CFG_1000) != 0 ? 1000 : (Speed & NET_CFG_100) != 0 ? 100 : 10,
    (Speed & NET_CFG_FULL_DUPLEX) != 0 ? "full" : "half"
    ));
}

VOID
GemSetMac (
  IN GEM              *Gem,
  IN EFI_MAC_ADDRESS  *Mac
  )
{
  UINT32  Index;

  // The controller uses an address from the moment that its second register is written
  Write (Gem, MAC_LOW (0), ReadUnaligned32 ((UINT32 *)&Mac->Addr[0]));
  Write (Gem, MAC_HIGH (0), ReadUnaligned16 ((UINT16 *)&Mac->Addr[4]));
  for (Index = 1; Index < 4; Index++) {
    Write (Gem, MAC_LOW (Index), 0);
  }
}

VOID
GemSetFilters (
  IN GEM     *Gem,
  IN UINT32  Filters
  )
{
  UINT32  Config;

  Config = Read (Gem, NET_CFG) & ~(UINT32)(NET_CFG_PROMISCUOUS | NET_CFG_MULTICAST | NET_CFG_NO_BROADCAST);
  if ((Filters & EFI_SIMPLE_NETWORK_RECEIVE_PROMISCUOUS) != 0) {
    Config |= NET_CFG_PROMISCUOUS;
  }

  // All of them: UEFI looks at the address again
  if ((Filters & (EFI_SIMPLE_NETWORK_RECEIVE_MULTICAST | EFI_SIMPLE_NETWORK_RECEIVE_PROMISCUOUS_MULTICAST)) != 0) {
    Config |= NET_CFG_MULTICAST;
  }

  if ((Filters & EFI_SIMPLE_NETWORK_RECEIVE_BROADCAST) == 0) {
    Config |= NET_CFG_NO_BROADCAST;
  }

  Write (Gem, HASH_LOW, MAX_UINT32);
  Write (Gem, HASH_HIGH, MAX_UINT32);
  Write (Gem, NET_CFG, Config);
}

// The address of a part of the memory that is shared with the controller, as the controller sees it
STATIC
UINT64
DeviceAddress (
  IN GEM             *Gem,
  IN volatile VOID   *Part
  )
{
  return Gem->Platform.DeviceAddress + ((UINTN)Part - (UINTN)Gem->Platform.Memory);
}

STATIC
VOID
ResetTxRing (
  IN GEM  *Gem
  )
{
  volatile GEM_DESCRIPTOR  *Descriptor;
  UINT64                   Address;
  UINTN                    Index;

  for (Index = 0; Index < TX_COUNT; Index++) {
    Descriptor              = &Gem->Platform.Memory->Tx[Index];
    Address                 = DeviceAddress (Gem, Gem->Platform.Memory->TxBuffer[Index]);
    Descriptor->Address     = (UINT32)Address;
    Descriptor->AddressHigh = (UINT32)RShiftU64 (Address, 32);
    Descriptor->Status      = TX_USED | (Index == TX_COUNT - 1 ? TX_WRAP : 0);
  }

  Write (Gem, TX_STATUS, MAX_UINT32);
  Address = DeviceAddress (Gem, Gem->Platform.Memory->Tx);
  Write (Gem, TX_RING_HIGH, (UINT32)RShiftU64 (Address, 32));
  Write (Gem, TX_RING, (UINT32)Address);
}

STATIC
VOID
ResetRxRing (
  IN GEM  *Gem
  )
{
  volatile GEM_DESCRIPTOR  *Descriptor;
  UINT64                   Address;
  UINTN                    Index;

  for (Index = 0; Index < RX_COUNT; Index++) {
    Descriptor              = &Gem->Platform.Memory->Rx[Index];
    Address                 = DeviceAddress (Gem, Gem->Platform.Memory->RxBuffer[Index]);
    Descriptor->Status      = 0;
    Descriptor->AddressHigh = (UINT32)RShiftU64 (Address, 32);
    Descriptor->Address     = (UINT32)Address | (Index == RX_COUNT - 1 ? RX_ADDRESS_WRAP : 0);
  }

  Gem->RxNext = 0;
  Write (Gem, RX_STATUS, MAX_UINT32);
  Address = DeviceAddress (Gem, Gem->Platform.Memory->Rx);
  Write (Gem, RX_RING_HIGH, (UINT32)RShiftU64 (Address, 32));
  Write (Gem, RX_RING, (UINT32)Address);
}

// This driver uses one queue. The others get a ring of one descriptor that is never free, and no frame may go to them.
STATIC
VOID
DisableOtherQueues (
  IN GEM  *Gem
  )
{
  volatile GEM_DESCRIPTOR  *Unused;
  UINT32                   Queues;
  UINT32                   Index;
  UINT32                   Address;

  Queues = Read (Gem, DESIGN_8);
  for (Index = 0; Index < DESIGN_8_TYPE_1 (Queues); Index++) {
    Write (Gem, SCREEN_TYPE_1 (Index), 0);
  }

  for (Index = 0; Index < DESIGN_8_TYPE_2 (Queues); Index++) {
    Write (Gem, SCREEN_TYPE_2 (Index), 0);
  }

  Unused            = Gem->Platform.Memory->Unused;
  Unused[0].Address = RX_ADDRESS_USED | RX_ADDRESS_WRAP;
  Unused[1].Status  = TX_USED | TX_WRAP;
  Queues            = Read (Gem, DESIGN_6) & DESIGN_6_QUEUES;
  for (Index = 1; Index < 16; Index++) {
    if ((Queues & (1U << Index)) != 0) {
      Address = (UINT32)DeviceAddress (Gem, &Unused[0]);
      Write (Gem, RX_QUEUE (Index), Address | QUEUE_DISABLE);
      Address = (UINT32)DeviceAddress (Gem, &Unused[1]);
      Write (Gem, TX_QUEUE (Index), Address | QUEUE_DISABLE);
    }
  }
}

VOID
GemStart (
  IN GEM  *Gem
  )
{
  GemStop (Gem);
  Write (Gem, NET_CTRL, NET_CTRL_MDIO | NET_CTRL_STAT_CLEAR);
  Write (
    Gem,
    DMA_CFG,
    DMA_CFG_64_BIT | DMA_CFG_DISCARD | DMA_CFG_RX_SIZE (BUFFER_SIZE) | DMA_CFG_FULL_MEMORY | DMA_CFG_BURST_16
    );
  if (Gem->Platform.AxiPipeline != 0) {
    Write (Gem, AXI_PIPELINE, Gem->Platform.AxiPipeline);
  }

  ZeroMem (Gem->TxCaller, sizeof (Gem->TxCaller));
  Gem->TxNext = 0;
  Gem->TxDone = 0;
  ResetTxRing (Gem);
  ResetRxRing (Gem);
  DisableOtherQueues (Gem);
  Write (Gem, NET_CTRL, NET_CTRL_MDIO | NET_CTRL_TX | NET_CTRL_RX);
}

// After this the controller does not touch the memory anymore. Frames that were still to be sent get some time for it.
VOID
GemStop (
  IN GEM  *Gem
  )
{
  UINTN  Time;

  if ((Read (Gem, NET_CTRL) & NET_CTRL_TX) != 0) {
    for (Time = 0; (Time < TX_TIMEOUT) && ((Read (Gem, TX_STATUS) & TX_STATUS_BUSY) != 0); Time += 10) {
      gBS->Stall (10);
    }
  }

  Write (Gem, NET_CTRL, NET_CTRL_MDIO);
  // Reading waits until the write has arrived. A frame that is being stored at this moment is finished first.
  Read (Gem, NET_CTRL);
  gBS->Stall (100);
  Write (Gem, INT_DISABLE, MAX_UINT32);
}

EFI_STATUS
GemSend (
  IN GEM    *Gem,
  IN VOID   *Frame,
  IN UINTN  Size
  )
{
  volatile GEM_DESCRIPTOR  *Descriptor;
  UINTN                    Next;

  Next = (Gem->TxNext + 1) % TX_COUNT;
  if (Next == Gem->TxDone) {
    return EFI_NOT_READY;
  }

  CopyMem (Gem->Platform.Memory->TxBuffer[Gem->TxNext], Frame, Size);
  Gem->TxCaller[Gem->TxNext] = Frame;
  Descriptor                 = &Gem->Platform.Memory->Tx[Gem->TxNext];
  MemoryFence ();
  // From here it belongs to the controller
  Descriptor->Status = (Descriptor->Status & TX_WRAP) | TX_LAST | (UINT32)Size;
  MemoryFence ();
  Gem->TxNext = Next;
  Write (Gem, NET_CTRL, Read (Gem, NET_CTRL) | NET_CTRL_TX_START);
  return EFI_SUCCESS;
}

// The controller stops after an error, and starts again at the first descriptor. The frames that were waiting are lost, as they
// can be on any network. Move them to the end of the ring: they are given back in order, and the next one is the first.
STATIC
VOID
RecoverTx (
  IN GEM  *Gem
  )
{
  VOID   *Waiting[TX_COUNT];
  UINTN  Count;

  Write (Gem, NET_CTRL, Read (Gem, NET_CTRL) & ~(UINT32)NET_CTRL_TX);
  for (Count = 0; Gem->TxDone != Gem->TxNext; Count++) {
    Waiting[Count] = Gem->TxCaller[Gem->TxDone];
    Gem->TxDone    = (Gem->TxDone + 1) % TX_COUNT;
  }

  Gem->TxNext = 0;
  Gem->TxDone = TX_COUNT - Count;
  CopyMem (&Gem->TxCaller[Gem->TxDone], Waiting, Count * sizeof (VOID *));
  ResetTxRing (Gem);
  Write (Gem, NET_CTRL, Read (Gem, NET_CTRL) | NET_CTRL_TX);
}

VOID *
GemSent (
  IN GEM  *Gem
  )
{
  VOID    *Frame;
  UINT32  Status;

  if (Gem->TxDone == Gem->TxNext) {
    return NULL;
  }

  if ((((volatile GEM_DESCRIPTOR *)&Gem->Platform.Memory->Tx[Gem->TxDone])->Status & TX_USED) == 0) {
    Status = Read (Gem, TX_STATUS);
    if ((Status & TX_STATUS_ERRORS) == 0) {
      if ((Status & TX_STATUS_BUSY) == 0) {
        // It can miss a frame that is added at the moment that it reaches the end
        Write (Gem, NET_CTRL, Read (Gem, NET_CTRL) | NET_CTRL_TX_START);
      }

      return NULL;
    }

    DEBUG ((DEBUG_WARN, "Gem: sending failed, status 0x%x\n", Status));
    RecoverTx (Gem);
  }

  Frame       = Gem->TxCaller[Gem->TxDone];
  Gem->TxDone = (Gem->TxDone + 1) % TX_COUNT;
  return Frame;
}

UINT8 *
GemNextFrame (
  IN  GEM    *Gem,
  OUT UINTN  *Size
  )
{
  volatile GEM_DESCRIPTOR  *Descriptor;
  UINT32                   Status;

  for ( ; ; ) {
    Descriptor = &Gem->Platform.Memory->Rx[Gem->RxNext];
    if ((Descriptor->Address & RX_ADDRESS_USED) == 0) {
      return NULL;
    }

    MemoryFence ();
    Status = Descriptor->Status;
    *Size  = Status & RX_LENGTH;
    if (((Status & RX_WHOLE_FRAME) == RX_WHOLE_FRAME) && (*Size >= HEADER_SIZE) && (*Size <= BUFFER_SIZE)) {
      return Gem->Platform.Memory->RxBuffer[Gem->RxNext];
    }

    GemReceived (Gem);
  }
}

// Give the buffer of the frame back to the controller
VOID
GemReceived (
  IN GEM  *Gem
  )
{
  volatile GEM_DESCRIPTOR  *Descriptor;

  Descriptor         = &Gem->Platform.Memory->Rx[Gem->RxNext];
  Descriptor->Status = 0;
  MemoryFence ();
  Descriptor->Address &= ~(UINT32)RX_ADDRESS_USED;
  Gem->RxNext          = (Gem->RxNext + 1) % RX_COUNT;
}
