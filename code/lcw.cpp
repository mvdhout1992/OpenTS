/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                     $Archive:: /G/wwlib/lcw.cpp                                            $*
 *                                                                                             *
 *                      $Author:: Neal_k                                                      $*
 *                                                                                             *
 *                     $Modtime:: 10/04/99 10:25a                                             $*
 *                                                                                             *
 *                    $Revision:: 4                                                           $*
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   LCW_Comp -- Performes LCW compression on a block of data.                                 *
 *   LCW_Uncomp -- Decompress an LCW encoded data block.                                       *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include	"always.h"
#include	"lcw.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>


/// <summary>
/// Decompresses an LCW encoded data block.
///
/// A leading zero byte selects the relative form, where the two offset-carrying copies reach
/// back from the current position instead of forward from the start of the destination. VQA
/// stores its palettes, codebooks and pointer data that way, because an absolute offset is a
/// word and cannot address past 64K.
/// </summary>
/// <param name="source">Compressed data.</param>
/// <param name="dest">Buffer to decompress into.</param>
/// <param name="length">Size of the destination buffer, or zero to decode without a bound. A
/// bounded call clamps every command against the room left, so a stream claiming more than the
/// caller allowed is truncated instead of running past the buffer.</param>
/// <returns>uint32_t; The number of destination bytes written.</returns>
uint32_t LCW_Uncomp(void const * source, void * dest, unsigned long length)
{
	/*
	** Uncompress data to the following codes in the format b = byte, w = word
	** n = byte code pulled from compressed data.
	**
	**   Command code, n        |Description
	** -----------------------------------------------------------------------
	** n=0xxxyyyy,yyyyyyyy      |short copy back y bytes and run x+3 from dest
	** n=10xxxxxx,n1,n2,...,nx+1|med length copy the next x+1 bytes from source
	** n=11xxxxxx,w1            |med copy from dest x+3 bytes from offset w1
	** n=11111111,w1,w2         |long copy from dest w1 bytes from offset w2
	** n=11111110,w1,b1         |long run of byte b1 for w1 bytes
	** n=10000000               |end of data reached
	*/

	unsigned char * source_ptr, * dest_ptr, * copy_ptr;
	unsigned char op_code, data;
	unsigned count;

	/* Copy the source and destination ptrs. */
	source_ptr = (unsigned char*) source;
	dest_ptr   = (unsigned char*) dest;

	bool const relative = (*source_ptr == 0);
	bool const bounded = (length != 0);
	unsigned char * const end = (unsigned char*) dest + length;

	if (relative) {
		source_ptr++;
	}

	for (;;) {

		long maxlen = 0;

		if (bounded) {
			maxlen = (long)(end - dest_ptr);

			if (maxlen <= 0) {
				return((uint32_t) (dest_ptr - (unsigned char*) dest));
			}
		}

		/* Read in the operation code. */
		op_code = *source_ptr++;

		if (!(op_code & 0x80)) {

			/* Do a short copy from destination. */
			count = (op_code >> 4) + 3;
			copy_ptr = dest_ptr - ((unsigned) *source_ptr++ + (((unsigned) op_code & 0x0f) << 8));

			if (bounded && (count > (unsigned) maxlen)) {
				count = (unsigned) maxlen;
			}

			while (count--) {
				*dest_ptr++ = *copy_ptr++;
			}

		} else {

			if (!(op_code & 0x40)) {

				if (op_code == 0x80) {

					/* Return # of destination bytes written. */
					return((unsigned long) (dest_ptr - (unsigned char*) dest));

				} else {

					/* Do a medium copy from source. */
					count = op_code & 0x3f;

					if (bounded && (count > (unsigned) maxlen)) {
						count = (unsigned) maxlen;
					}

					while (count--) {
						*dest_ptr++ = *source_ptr++;
					}
				}

			} else {

				if (op_code == 0xfe) {

					/* Do a long run. */
					count = *source_ptr + ((unsigned) *(source_ptr + 1) << 8);
					data = *(source_ptr + 2);
					source_ptr += 3;

					if (bounded && (count > (unsigned) maxlen)) {
						count = (unsigned) maxlen;
					}


					while (count--) {
						*dest_ptr++ = data;
					}

				} else {

					if (op_code == 0xff) {

						/* Do a long copy from destination. */
						count = *source_ptr + ((unsigned) *(source_ptr + 1) << 8);
						size_t const offset = *(source_ptr + 2) + ((unsigned) *(source_ptr + 3) << 8);
						copy_ptr = relative ? (dest_ptr - offset) : ((unsigned char*)dest + offset);
						source_ptr += 4;

						if (bounded && (count > (unsigned) maxlen)) count = (unsigned) maxlen;

						while (count--) {
							*dest_ptr++ = *copy_ptr++;
						}

					} else {

						/* Do a medium copy from destination. */
						count = (op_code & 0x3f) + 3;
						size_t const offset = *source_ptr + ((unsigned) *(source_ptr + 1) << 8);
						copy_ptr = relative ? (dest_ptr - offset) : ((unsigned char*)dest + offset);
						source_ptr += 2;

						if (bounded && (count > (unsigned) maxlen)) count = (unsigned) maxlen;

						while (count--) {
							*dest_ptr++ = *copy_ptr++;
						}
					}
				}
			}
		}
	}
}


/// <summary>
/// Decompresses an LCW encoded data block that may be damaged.
/// Nothing outside the two buffers is read or written, whatever the block holds. The source may
/// lie at the end of the destination buffer, as LCW_Uncomp allows.
/// </summary>
/// <param name="dest_size">The number of bytes the block must expand to. Output past it is
/// dropped.</param>
/// <returns>bool; Did the block fill the destination? If not, its contents are
/// unspecified.</returns>
bool LCW_Uncomp_Safe(void const * source, int source_size, void * dest, int dest_size)
{
	uint8_t const * src = static_cast<uint8_t const *>(source);
	uint8_t const * const src_end = src + source_size;
	uint8_t * const first = static_cast<uint8_t *>(dest);
	ptrdiff_t written = 0;

	auto word = [&src]() {
		ptrdiff_t const value = src[0] | (src[1] << 8);
		src += 2;
		return(value);
	};

	if (source_size < 1) {
		return(false);
	}

	bool const relative = (*src == 0);
	if (relative) {
		src++;
	}

	while (written < dest_size) {
		if (src == src_end) {
			return(false);
		}

		uint8_t const op_code = *src++;
		ptrdiff_t const left = src_end - src;
		ptrdiff_t const room = dest_size - written;

		if (op_code == 0x80) {
			return(false);
		}

		if ((op_code & 0xC0) == 0x80) {
			ptrdiff_t const count = std::min<ptrdiff_t>(op_code & 0x3F, room);
			if (left < count) {
				return(false);
			}
			memmove(first + written, src, count);
			src += count;
			written += count;
			continue;
		}

		if (op_code == 0xFE) {
			if (left < 3) {
				return(false);
			}
			ptrdiff_t const count = std::min(word(), room);
			memset(first + written, *src++, count);
			written += count;
			continue;
		}

		ptrdiff_t count;
		ptrdiff_t from;
		if (!(op_code & 0x80)) {
			if (left < 1) {
				return(false);
			}
			count = (op_code >> 4) + 3;
			from = written - (((op_code & 0x0F) << 8) | *src++);
		} else {
			if (left < (op_code == 0xFF ? 4 : 2)) {
				return(false);
			}
			count = (op_code == 0xFF) ? word() : (op_code & 0x3F) + 3;
			ptrdiff_t const offset = word();
			from = relative ? (written - offset) : offset;
		}

		if (from < 0 || from >= written) {
			return(false);
		}

		// The ranges may overlap, and a repeat then copies bytes this loop has just written.
		for (count = std::min(count, room); count > 0; count--) {
			first[written++] = first[from++];
		}
	}
	return(true);
}


/***********************************************************************************************
 * LCW_Comp -- Performes LCW compression on a block of data.                                   *
 *                                                                                             *
 *    This routine will compress a block of data using the LCW compression method. LCW has     *
 *    the primary characteristic of very fast uncompression at the expense of very slow        *
 *    compression times.                                                                       *
 *                                                                                             *
 * INPUT:   source   -- Pointer to the source data to compress.                                *
 *                                                                                             *
 *          dest     -- Pointer to the destination location to store the compressed data       *
 *                      to.                                                                    *
 *                                                                                             *
 *          datasize -- The size (in bytes) of the source data to compress.                    *
 *                                                                                             *
 * OUTPUT:  Returns with the number of bytes of output data stored into the destination        *
 *          buffer.                                                                            *
 *                                                                                             *
 * WARNINGS:   Be sure that the destination buffer is big enough. LCW_Comp_Bound() gives the   *
 *             maximum size required for the destination buffer.                               *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/20/1997 JLB : Created.                                                                 *
 *=============================================================================================*/

int LCW_Comp(void const * source, void * dest, int datasize)
{
	uint8_t const * const start = static_cast<uint8_t const *>(source);
	uint8_t * const first = static_cast<uint8_t *>(dest);
	uint8_t const * const end_of_data = start + datasize;

	uint8_t const * srcptr = start;
	uint8_t * dstptr = first;

	/*
	 * The first command is always a run of literals, opened here and extended in place as
	 * more of them are emitted.
	 */
	bool inlen = true;
	uint8_t * lenoff = dstptr;

	*dstptr++ = 0x81;
	*dstptr++ = *srcptr++;

	while (srcptr < end_of_data) {
		uint8_t * ndest = dstptr;
		uint8_t const * search = start;
		uint8_t const * matchoff = start;
		ptrdiff_t count = 1;

		/*
		 * Find the longest run of earlier data that repeats at the current position. A
		 * single byte repeated far enough is worth a command of its own and is emitted
		 * straight away, without disturbing the search.
		 */
		while (true) {
			uint8_t const value = *srcptr;
			ptrdiff_t const left = end_of_data - srcptr;
			if (left > 64 && value == srcptr[64]) {

				ptrdiff_t matched = 0;

				while (matched < left && srcptr[matched] == value) {
					matched++;
				}

				/*
				 * A run that reaches the end of the source is counted one short,
				 * because the scan it replaces stepped past the last byte it read.
				 * Callers hold the bytes that count produces, so it stays.
				 */
				ptrdiff_t const runlength = (matched < left) ? matched : (left - 1);

				if (runlength >= 65) {
					inlen = false;
					srcptr += runlength;
					dstptr = ndest;

					*dstptr++ = 0xFE;
					*dstptr++ = static_cast<uint8_t>(runlength & 0xFF);
					*dstptr++ = static_cast<uint8_t>((runlength >> 8) & 0xFF);
					*dstptr++ = value;

					ndest = dstptr;
					continue;
				}
			}

			ptrdiff_t const window = srcptr - search;

			if (window <= 0) {
				break;
			}

			/*
			 * Look for somewhere earlier the current byte appears.
			 */
			uint8_t const * found = nullptr;

			for (ptrdiff_t i = 0; i < window; i++) {
				uint8_t const candidate = *search++;

				if (candidate == value) {
					found = search;
					break;
				}
			}

			if (found == nullptr) {
				break;
			}

			/*
			 * Reject the candidate cheaply before measuring it: if the byte that would
			 * end a run at least as long as the best so far does not agree, it cannot
			 * beat it.
			 */
			if (srcptr[count - 1] != search[count - 2]) {
				continue;
			}

			ptrdiff_t const room = end_of_data - srcptr;
			ptrdiff_t length = 0;

			while (length < room && srcptr[length] == (search - 1)[length]) {
				length++;
			}

			if (length < count) {
				continue;
			}

			count = length;
			matchoff = search - 1;
		}

		dstptr = ndest;

		if (count > 2) {
			size_t const back = static_cast<size_t>(srcptr - matchoff);

			if (count <= 10 && back <= 0x0FFF) {

				/*
				 * Short run: three bits of length and twelve of distance, packed into
				 * two bytes.
				 */
				*dstptr++ = static_cast<uint8_t>((static_cast<size_t>(count - 3) << 4) | ((back >> 8) & 0x0F));
				*dstptr++ = static_cast<uint8_t>(back & 0xFF);
			} else {
				if (count <= 64) {
					*dstptr++ = static_cast<uint8_t>(0xC0 | (count - 3));
				} else {
					*dstptr++ = 0xFF;
					*dstptr++ = static_cast<uint8_t>(count & 0xFF);
					*dstptr++ = static_cast<uint8_t>((count >> 8) & 0xFF);
				}

				/*
				 * The longer forms carry the match's position from the start of the
				 * data rather than its distance back from here.
				 */
				size_t const offset = static_cast<size_t>(matchoff - start);

				*dstptr++ = static_cast<uint8_t>(offset & 0xFF);
				*dstptr++ = static_cast<uint8_t>((offset >> 8) & 0xFF);
			}

			srcptr += count;
			inlen = false;
		} else {

			/*
			 * Nothing worth referencing, so the byte goes out as a literal. A length
			 * command counts up to 0x3F bytes before another has to be opened.
			 */
			if (!inlen || *lenoff == 0xBF) {
				lenoff = dstptr;
				*dstptr++ = 0x80;
			}

			(*lenoff)++;
			*dstptr++ = *srcptr++;
			inlen = true;
		}
	}

	*dstptr++ = 0x80;

	return(static_cast<int>(dstptr - first));
}
