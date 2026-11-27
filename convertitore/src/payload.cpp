/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "payload.h"

extern "C" {
extern const uint8_t scummvm_aga_payload[];
extern const uint8_t scummvm_aga_payload_end[];
}

namespace conv {

const uint8_t *payloadData() {
	return scummvm_aga_payload;
}

size_t payloadSize() {
	return (size_t)(scummvm_aga_payload_end - scummvm_aga_payload);
}

} // namespace conv
