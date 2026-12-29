#pragma once

#include <furi.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Append the indices of the set bits in `bitmap` (scanned over [0, count)) to `out`, ascending, as
// space-separated decimals -- e.g. "5 6 7 ". Bit N is index N. The bitmap marks which blocks failed to
// write, and the list is shown on the ISO15693 details screen.
void nfc_magic_partial_details_append_indices(
    FuriString* out,
    const uint8_t* bitmap,
    uint16_t count);

// Is any bit set in `bitmap` over [0, count)? The same range convention as append_indices, so a caller
// can ask "will that print anything" over exactly the range it is about to print, rather than tallying
// bits itself and comparing to zero, which is an existence test written as a count.
bool nfc_magic_partial_details_any_index(const uint8_t* bitmap, uint16_t count);

#ifdef __cplusplus
}
#endif
