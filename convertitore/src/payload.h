/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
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

/**
 * The ScummVM-AGA package (zip of the ScummVM-AGA folder: ScummVM,
 * ScummVM-v7, data/, README-AGA.txt, Sorgenti/, ...) linked into the program
 * by payload.S (.incbin), copied onto the HDF disks.
 */
const uint8_t *payloadData();
size_t payloadSize();

} // namespace conv

#endif
