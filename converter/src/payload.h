/* ScummVM-AGA Converter - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef CONV_PAYLOAD_H
#define CONV_PAYLOAD_H

#include <cstddef>
#include <cstdint>

namespace conv {

// ScummVM-AGA package zip (executables, data/, README-AGA.txt, ...) linked in
// by payload.S (.incbin). The HDF and the standalone LHA take their files from it.
const uint8_t *payloadData();
size_t payloadSize();

} // namespace conv

#endif
