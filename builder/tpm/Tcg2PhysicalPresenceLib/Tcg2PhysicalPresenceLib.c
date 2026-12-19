/** @file
  The operating system cannot ask this firmware to change the TPM at the next start, such as to clear it or to choose other
  PCR banks. This has the two functions that Tcg2Dxe needs to answer that.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <PiDxe.h>
#include <IndustryStandard/TcgPhysicalPresence.h>
#include <Library/Tcg2PhysicalPresenceLib.h>

UINT32
EFIAPI
Tcg2PhysicalPresenceLibSubmitRequestToPreOSFunction (
  IN UINT32  OperationRequest,
  IN UINT32  RequestParameter
  )
{
  return TCG_PP_SUBMIT_REQUEST_TO_PREOS_NOT_IMPLEMENTED;
}

UINT32
EFIAPI
Tcg2PhysicalPresenceLibReturnOperationResponseToOsFunction (
  OUT UINT32  *MostRecentRequest,
  OUT UINT32  *Response
  )
{
  *MostRecentRequest = 0;
  *Response          = 0;
  return TCG_PP_RETURN_TPM_OPERATION_RESPONSE_SUCCESS;
}
