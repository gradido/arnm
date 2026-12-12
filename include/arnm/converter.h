#ifndef ARNM_CONVERTER_H
#define ARNM_CONVERTER_H

#include "arnm/memory_block.h"
#include "arnm/result.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup arnm_converter arnm_converter
 * @brief Numbers and raw bytes rendered as text, and read back.
 *
 * Two families live here. The first turns a uint64_t or an int64_t into decimal digits with the
 * LR-algorithm, and measures how many places that will take before a single one is written. The
 * second carries bytes across to lowercase hex and back, whole blocks of them or a uuid in its
 * canonical 8-4-4-4-12 form. Both are built for hot paths: no allocation, no format string
 * parsing, every destination sized by the caller.
 *
 * @warning Neither the hex pair nor the base64 pair runs in constant time, so none of them
 * belongs on secret material. The base64 pair reads a lookup table both ways, which is a measured
 * choice and not a shortcut: computing the characters instead was tried in both directions and
 * came out slower in both -- twice over for the encoder, and worse for the decoder, which has
 * to answer "is this base64 at all" once per character. `converter.c` carries the figures at
 * each table. libsodium's pair is the constant time one and is around eight times slower for
 * it. Payloads that are already encrypted or already public are
 * what this is for, and for those the timing carries nothing. That is not a matter of how it is
 * written: arnm_binary_to_hex() computes each digit instead of looking it up, and in an optimised
 * build its vectorised body really is branchless -- but the scalar path beside it, which takes the
 * remainder and takes short inputs whole, compiles to a compare and a jump on the nibble. Rewriting
 * the conditional as an arithmetic mask does not move it; the compiler turns that back into a
 * branch as well, and an unoptimised build has no vector path at all. The base64 pair reads lookup
 * tables on top of that; the uuid pair is this same hex pair with the separators moved, and
 * inherits exactly this. Keys, seeds and passphrases belong in a crypto library's constant time
 * conversion -- arnm links none and offers none. Hashes, transaction ids, public keys, uuids and
 * anything else already public are exactly what these are for.
 * @{
 */

/**
 * @brief Transform a uint64_t into its string representation using the LR-algorithm.
 *
 * The LR-algorithm streams digits efficiently through optimized processing. See:
 * https://medium.com/data-science/34-faster-integer-to-string-conversion-algorithm-c72453d25352
 *
 * @param[out] buffer      Destination buffer receiving the resulting string.
 * @param[in]  bufferSize  Size of buffer (must contain result + null terminator).
 * @param[in]  value       The uint64_t value to transform.
 *
 * @return
 *   Characters written (excluding '\0'). If buffer is too small, returns
 *   the length that would have been needed -- a hint for the caller.
 *
 * @whisper Number becomes word, digit by digit
 */
uint8_t arnm_uint64_to_string(char *buffer, uint8_t bufferSize, uint64_t value);
/**
 * @brief As arnm_uint64_to_string(), for a signed value.
 *
 * A negative number is written with a leading '-', which counts towards the return value and
 * towards the space @p buffer has to have.
 *
 * @param[out] buffer     Destination buffer receiving the resulting string.
 * @param[in]  bufferSize Size of buffer (must contain result + sign + null terminator).
 * @param[in]  value      The int64_t value to transform.
 * @return Characters written (excluding '\0'), or the length that would have been needed when
 *         @p buffer is too small.
 * @whisper The same digits, and the sign that leads them
 */
uint8_t arnm_int64_to_string(char *buffer, uint8_t bufferSize, int64_t value);

/**
 * @brief Convert a uint64_t to string, when its length is already known.
 *
 * Optimized for hot paths: skips redundant size calculation when length flows in
 * from a prior call to arnm_uint64_to_string_size. Reduces overhead in tight loops.
 *
 * @param[out] buffer      Destination buffer, must be at least stringSize + 1 bytes.
 * @param[in]  value       The uint64_t value to transform.
 * @param[in]  stringSize  Pre-calculated string length (from arnm_uint64_to_string_size).
 *
 * @return
 *   Number of characters written (excluding '\0').
 *
 * @note Caller is responsible for ensuring buffer space is adequate.
 *
 * @whisper When size is known, conversion becomes a smooth stride
 */
uint8_t arnm_uint64_to_string_known_string_size(char *buffer, uint64_t value, uint8_t stringSize);
/**
 * @brief As arnm_uint64_to_string_known_string_size(), for a signed value.
 *
 * @param[out] buffer     Destination buffer, at least @p stringSize + 1 bytes.
 * @param[in]  value      The int64_t value to transform.
 * @param[in]  stringSize Pre-calculated length from arnm_int64_to_string_size(), sign included.
 * @return Number of characters written (excluding '\0').
 * @note Caller is responsible for ensuring buffer space is adequate.
 */
uint8_t arnm_int64_to_string_known_string_size(char *buffer, int64_t value, uint8_t stringSize);

/**
 * @brief Measure the length of a uint64_t's string representation.
 *
 * Calculates exactly how many character-places a number will need before
 * conversion. Useful for pre-allocating buffers or coordinating with
 * arnm_uint64_to_string_known_string_size to avoid double-calculation.
 *
 * @param[in] value  The uint64_t value to measure.
 *
 * @return
 *   String length in characters (excluding null terminator).
 *
 * @whisper Know the shape before filling the space
 */
uint8_t arnm_uint64_to_string_size(uint64_t value);
/**
 * @brief As arnm_uint64_to_string_size(), for a signed value.
 *
 * @param[in] value The int64_t value to measure.
 * @return String length in characters (excluding null terminator), counting the '-' of a
 *         negative value.
 */
uint8_t arnm_int64_to_string_size(int64_t value);

/** @brief Characters the hex of @p bin_size bytes takes, its terminator counted.
 *
 *  @warning Wraps above @ref ARNM_HEX_MAX_BINARY_SIZE, where the answer would not fit a
 *           uint32_t. The calls below refuse such a size with
 *           @ref ARNM_ERROR_ARITHMETIC_OVERFLOW; a caller evaluating this macro itself is on
 *           its own with it, as with every macro.
 */
#define ARNM_HEX_STRING_LENGTH(bin_size) ((bin_size) * 2u + 1u)

/** @brief Most bytes that can be written as hex -- 2147483647.
 *
 *  One more would need 4294967297 characters with its terminator, which no uint32_t holds.
 */
#define ARNM_HEX_MAX_BINARY_SIZE ((UINT32_MAX - 1u) / 2u)
/** @brief Bytes the hex string of @p hex_size characters spells, terminator not counted. */
#define ARNM_HEX_BINARY_SIZE(hex_size) ((hex_size) / 2u)

/**
 * @brief Write @p data as lowercase hex into a buffer the caller sized.
 *
 * Each byte becomes two characters in order, and a terminator closes the run. Nothing is
 * allocated and nothing is remembered: the bytes flow through and the buffer holds what is
 * left.
 *
 * The size is passed beside the pointer rather than carried in a block, which is what lets a
 * caller encode a slice of a larger buffer, or -- as arnm_json_writer_add_hex() does -- format
 * straight into storage that is not a block at all.
 *
 * @param[out] result_buffer Expected to hold @ref ARNM_HEX_STRING_LENGTH(size) bytes. Not
 *                           checkable from here -- sizing it is the caller's part of the
 *                           contract.
 * @param[in]  data          Bytes to encode; not NULL, and a valid pointer even where @p size
 *                           is 0.
 * @param[in]  size          How many. 0 writes the empty string -- @ref
 *                           ARNM_HEX_STRING_LENGTH(0) is the one byte that takes -- so a
 *                           caller encoding a blob that may be absent needs no case for it.
 * @retval ARNM_SUCCESS             Hex written, terminator included.
 * @retval ARNM_ERROR_NULL_POINTER  @p result_buffer or @p data is NULL.
 * @retval ARNM_ERROR_ARITHMETIC_OVERFLOW @p size is above @ref ARNM_HEX_MAX_BINARY_SIZE, so the
 *                                     hex of it could not be measured in a uint32_t. Refused
 *                                     before anything is written and before either pointer is
 *                                     read.
 * @note Not constant time; see the warning on this group.
 * @whisper Every byte says its name twice, in the same quiet alphabet
 */
arnm_result arnm_binary_to_hex(char *result_buffer, const uint8_t *data, const uint32_t size);

/** @brief @ref arnm_binary_to_hex() for bytes that already travel as a block. */
static inline arnm_result arnm_binary_block_to_hex(
    char *result_buffer, const arnm_memory_block *data
) {
  if (!data) return ARNM_ERROR_NULL_POINTER;
  return arnm_binary_to_hex(result_buffer, data->data, data->size);
}

/**
 * @brief @ref arnm_binary_to_hex() with the buffer drawn from @p allocator rather than passed in.
 *
 * @param[out]    out       Receives the hex, terminator included; give it back with
 *                          `arnm_memory_block_free()`. Untouched unless the call succeeds.
 * @param[in]     data      Bytes to encode; not NULL.
 * @param[in]     size      How many; not 0.
 * @param[in,out] allocator Where the buffer comes from, or NULL for the host.
 * @return As @ref arnm_binary_to_hex(), plus what the allocation answered.
 * @note The size is measured here and not left to @ref arnm_binary_to_hex(), so the bound has
 *       to be tested here too: a wrapped length would otherwise be handed to the allocator as a
 *       small, plausible number and the encode would then write past what it answered.
 */
static inline arnm_result arnm_binary_to_hex_alloc(
    arnm_memory_block *out, const uint8_t *data, const uint32_t size, arnm *allocator
) {
  if (!out || !data) return ARNM_ERROR_NULL_POINTER;
  if (size > ARNM_HEX_MAX_BINARY_SIZE) return ARNM_ERROR_ARITHMETIC_OVERFLOW;
  arnm_result result = arnm_memory_block_alloc(out, ARNM_HEX_STRING_LENGTH(size), allocator);
  if (result != ARNM_SUCCESS) return result;
  return arnm_binary_to_hex((char *)out->data, data, size);
}

/**
 * @brief Read a hex string back into the bytes it spells, over a length the caller already has.
 *
 * Both digit cases are accepted. Nothing is skipped: a separator between the bytes makes the
 * string undecodable rather than being ignored.
 *
 * The length is passed rather than measured, which is what lets this decode a run of characters
 * that is not a C string -- a slice of a larger buffer, or a JSON member whose bytes the parser
 * already counted. Exactly @p hex_size characters are read and a NUL among them is a character
 * like any other, and not a hex digit, so it is refused rather than treated as an early end.
 *
 * @param[out] result_buffer Expected to hold @p hex_size / 2 bytes. Those bytes are set to all
 *                           zeros when the string turns out not to be hex, so a caller that
 *                           overlooks the result code never reads half converted bytes. Only
 *                           what this call decoded is cleared; whatever the buffer held before
 *                           belongs to the caller and is left alone.
 * @param[in]  hex           Characters to read; not NULL. No terminator is required and none is
 *                           looked for.
 * @param[in]  hex_size      Characters in @p hex: even. 0 writes no bytes and is a success --
 *                           an empty run spells nothing, which is an answer.
 * @retval ARNM_SUCCESS             @p hex_size / 2 bytes written.
 * @retval ARNM_ERROR_NULL_POINTER  @p result_buffer or @p hex is NULL.
 * @retval ARNM_ERROR_INVALID_PARAM @p hex_size is odd. Refused before anything is written, so
 *                                     @p result_buffer is left exactly as the caller had it --
 *                                     there is nothing of this call's making in it to clear.
 * @retval ARNM_ERROR_DECODE_FAILED @p hex holds a character that is not a hex digit. The
 *                                     @p hex_size / 2 bytes are zeroed.
 * @note Not constant time; see the warning on this group.
 * @whisper Two characters settle back into the one byte they came from
 */
arnm_result arnm_binary_from_hex_with_known_hex_size(
    uint8_t *result_buffer, const char *hex, size_t hex_size
);

/**
 * @brief Read a NUL terminated hex string back into the bytes it spells.
 *
 * @ref arnm_binary_from_hex_with_known_hex_size() over the length `strlen()` reports, which is
 * the shape a caller holding a plain C string wants. Everything that call promises holds here,
 * an empty string included: `""` measures 0, writes no bytes and answers @ref ARNM_SUCCESS.
 *
 * @param[out] result_buffer Expected to hold `strlen(hex) / 2` bytes; see the sized call.
 * @param[in]  hex           Null terminated string of an even, non zero number of hex digits.
 * @return What @ref arnm_binary_from_hex_with_known_hex_size() answers.
 * @whisper The string measures itself before it settles back into bytes
 */
static inline arnm_result arnm_binary_from_hex(uint8_t *result_buffer, const char *hex) {
  if (!hex) { return ARNM_ERROR_NULL_POINTER; }
  return arnm_binary_from_hex_with_known_hex_size(result_buffer, hex, strlen(hex));
}

/**
 * @brief Characters the base64 of @p size bytes takes, terminator not counted.
 *
 * Three bytes become four characters, and a last group of one or two is padded out to four with
 * `=`. The figure is therefore exact and not a bound, which is what lets a caller size a buffer
 * from it and a writer count a field before it exists.
 */
#define ARNM_BASE64_STRING_LENGTH(size) ((((size) + 2u) / 3u) * 4u)

/** @brief Most bytes that can be written as base64 -- 3221225469.
 *
 *  One more rounds up to a group whose four characters and terminator pass what a uint32_t
 *  holds. @ref ARNM_BASE64_STRING_LENGTH() wraps above this; the calls below refuse it with
 *  @ref ARNM_ERROR_ARITHMETIC_OVERFLOW.
 */
#define ARNM_BASE64_MAX_BINARY_SIZE (((UINT32_MAX - 1u) / 4u) * 3u)

/** @brief Bytes the base64 string of @p length characters can decode to, at most. */
#define ARNM_BASE64_BINARY_SIZE(length) (((length) / 4u) * 3u)

/**
 * @brief Write @p data as base64 into a buffer the caller sized.
 *
 * The standard alphabet -- `A-Z`, `a-z`, `0-9`, `+`, `/` -- padded to a multiple of four with
 * `=`. That is what `atob()` in a browser reads and what every base64 tool means when it says
 * base64 with no further word; the URL safe alphabet is a different one and is not written here.
 *
 * Four characters where hex needs six, so a payload that travels as text costs a third less.
 * Reach for hex instead where a person will compare the value against another tool's output --
 * a key, a hash, a transaction id.
 *
 * As @ref arnm_binary_to_hex(), the size travels beside the pointer rather than inside a block,
 * so a slice encodes as readily as a whole buffer.
 *
 * @param[out] result_buffer Expected to hold @ref ARNM_BASE64_STRING_LENGTH(size) + 1 bytes.
 *                           Not checkable from here -- sizing it is the caller's part of the
 *                           contract.
 * @param[in]  data          Bytes to encode; not NULL, and a valid pointer even where @p size
 *                           is 0.
 * @param[in]  size          How many. 0 writes the empty string, as on the decoding side, where
 *                           an empty run has always answered no bytes.
 * @retval ARNM_SUCCESS             Base64 written, terminator included.
 * @retval ARNM_ERROR_NULL_POINTER  @p result_buffer or @p data is NULL.
 * @retval ARNM_ERROR_ARITHMETIC_OVERFLOW @p size is above @ref ARNM_BASE64_MAX_BINARY_SIZE, so
 *                                     the base64 of it could not be measured in a uint32_t.
 *                                     Refused before anything is written and before either
 *                                     pointer is read.
 * @note Not constant time; see the warning on this group.
 * @whisper Three bytes fold into four letters, and the last group is made whole
 */
arnm_result arnm_binary_to_base64(char *result_buffer, const uint8_t *data, const uint32_t size);

/** @brief @ref arnm_binary_to_base64() for bytes that already travel as a block. */
static inline arnm_result arnm_binary_block_to_base64(
    char *result_buffer, const arnm_memory_block *data
) {
  if (!data) return ARNM_ERROR_NULL_POINTER;
  return arnm_binary_to_base64(result_buffer, data->data, data->size);
}

/**
 * @brief @ref arnm_binary_to_base64() with the buffer drawn from @p allocator.
 *
 * @param[out]    out       Receives the base64, terminator included; give it back with
 *                          `arnm_memory_block_free()`. Untouched unless the call succeeds.
 * @param[in]     data      Bytes to encode; not NULL.
 * @param[in]     size      How many; not 0.
 * @param[in,out] allocator Where the buffer comes from, or NULL for the host.
 * @return As @ref arnm_binary_to_base64(), plus what the allocation answered.
 * @note `+ 1u`, because @ref ARNM_BASE64_STRING_LENGTH() counts characters and not the
 *       terminator @ref arnm_binary_to_base64() writes after them -- unlike
 *       @ref ARNM_HEX_STRING_LENGTH(), which counts it. The block is therefore one byte longer
 *       than the text in it, and `out->size` says so.
 */
static inline arnm_result arnm_binary_to_base64_alloc(
    arnm_memory_block *out, const uint8_t *data, const uint32_t size, arnm *allocator
) {
  if (!out || !data) return ARNM_ERROR_NULL_POINTER;
  if (size > ARNM_BASE64_MAX_BINARY_SIZE) return ARNM_ERROR_ARITHMETIC_OVERFLOW;
  arnm_result result =
      arnm_memory_block_alloc(out, ARNM_BASE64_STRING_LENGTH(size) + 1u, allocator);
  if (result != ARNM_SUCCESS) return result;
  return arnm_binary_to_base64((char *)out->data, data, size);
}

/**
 * @brief Read a base64 string back into the bytes it spells.
 *
 * The standard alphabet and nothing beside it: whitespace, a newline or a character from the
 * URL safe alphabet makes the string undecodable rather than being skipped. Padding is required
 * and is checked -- a string whose length is not a multiple of four is refused, and so is a `=`
 * anywhere but in the last group.
 *
 * @param[out] result_buffer Expected to hold ARNM_BASE64_BINARY_SIZE(strlen(base64)) bytes.
 *                           Those bytes are set to all zeros when the string turns out not to
 *                           be base64, so a caller that overlooks the result code never reads
 *                           half converted bytes.
 * @param[out] out_size      Receives the bytes actually written, which the padding decides;
 *                           not NULL. Untouched unless the call succeeds.
 * @param[in]  base64        Null terminated string. Empty is allowed and writes nothing.
 * @retval ARNM_SUCCESS             @p out_size bytes written.
 * @retval ARNM_ERROR_NULL_POINTER  @p result_buffer, @p out_size or @p base64 is NULL.
 * @retval ARNM_ERROR_INVALID_PARAM @p base64 has a length that is not a multiple of four.
 *                                     Refused before anything is written.
 * @retval ARNM_ERROR_DECODE_FAILED @p base64 holds a character the alphabet does not have, or
 *                                     padding where none belongs. The output is zeroed.
 * @note Not constant time; see the warning on this group.
 * @whisper Four letters settle back into the three bytes they came from
 */
arnm_result arnm_binary_from_base64(uint8_t *result_buffer, uint32_t *out_size, const char *base64);

/**
 * @brief Read a base64 string back into the bytes it spells, over the string itself.
 *
 * @ref arnm_binary_from_base64() where the caller owns the characters and does not need them
 * afterwards -- a field borrowed out of a document parsed in place, a buffer that arrived off a
 * socket. The bytes are written over the front of the same buffer, so there is no second
 * allocation to size, none to free, and no cache line touched that the string was not already
 * on: three bytes go where four characters were, always behind the read that produced them.
 *
 * The alphabet, the padding rules and what counts as undecodable are the ones
 * @ref arnm_binary_from_base64() documents; only the buffer and the length differ. The length
 * is passed rather than measured, because the caller of an in place decode usually has it and a
 * borrowed field is not always terminated.
 *
 * @param[in,out] base64   The characters on the way in, the bytes on the way out; not NULL.
 *                         Read as @p length characters, written as @p out_size bytes at its
 *                         front. Need not be NUL terminated, and no terminator is written --
 *                         @p out_size is what says how far the bytes go.
 * @param[in]     length   Characters to read, terminator not counted. Zero is allowed, decodes
 *                         to nothing and leaves the buffer alone.
 * @param[out]    out_size Receives the bytes actually written, which the padding decides; not
 *                         NULL. Untouched unless the call succeeds.
 * @retval ARNM_SUCCESS             @p out_size bytes written at the front of @p base64.
 * @retval ARNM_ERROR_NULL_POINTER  @p base64 or @p out_size is NULL.
 * @retval ARNM_ERROR_INVALID_PARAM @p length is not a multiple of four. Refused before anything
 *                                  is written, so the string is left as it was.
 * @retval ARNM_ERROR_DECODE_FAILED @p base64 holds a character the alphabet does not have, or
 *                                  padding where none belongs. The bytes a decode would have
 *                                  written are zeroed, as in the copying call.
 * @warning The string does not survive this, whatever the call answers: on success its front
 *          holds bytes, and on @ref ARNM_ERROR_DECODE_FAILED that same front holds zeros.
 *          A caller that still needs the characters wants @ref arnm_binary_from_base64().
 * @note What this saves is the buffer and not the time. Against the copying call in
 *       bench_binaryToString it runs 1.01x to 1.04x from 1 KiB to 1 MiB and about 1.05x at
 *       8 MiB: the decode moves around 1.5 GB/s, far under what the memory it stops touching
 *       could have delivered, so the second buffer was never what it waited on. Reach for this
 *       one to be rid of the allocation, not to go faster.
 * @note Not constant time; see the warning on this group.
 * @whisper The letters lie down as the bytes they always were, without leaving the page
 */
arnm_result arnm_binary_from_base64_insitu(char *base64, uint32_t length, uint32_t *out_size);

/**
 * @brief Bytes @p base64 really decodes to, padding read rather than assumed.
 *
 * @ref ARNM_BASE64_BINARY_SIZE() answers what a length of characters can hold at most, which is
 * what a buffer is sized by. This answers what this particular string will write, which is what
 * an allocation is measured by: the last group carries one, two or three bytes, and only the
 * `=` at the end of it says which. The two differ by at most two bytes -- and an arena handed
 * two bytes it is never given back is an arena that ends short of the read that follows it.
 *
 * Nothing is decoded and nothing is written; only the last two characters are looked at.
 *
 * @param[in]  base64   The string; not NULL. Need not be NUL terminated.
 * @param[in]  length   Characters in @p base64, terminator not counted. Zero is allowed and
 *                      answers zero.
 * @param[out] out_size Receives the byte count; not NULL. Untouched unless the call succeeds.
 * @retval ARNM_SUCCESS             @p out_size holds what a decode would write.
 * @retval ARNM_ERROR_NULL_POINTER  @p base64 or @p out_size is NULL.
 * @retval ARNM_ERROR_DECODE_FAILED @p length is not a multiple of four, so the string is not
 *                                  base64 at all. @ref arnm_binary_from_base64() calls the same
 *                                  condition @ref ARNM_ERROR_INVALID_PARAM, because there it is
 *                                  a caller writing through a buffer; here a string is only
 *                                  being asked what it is.
 * @whisper Counted before a single byte is lifted
 */
arnm_result arnm_base64_binary_size(const char *base64, uint32_t length, uint32_t *out_size);

/** @brief Bytes a uuid occupies in binary form. */
#define ARNM_UUID_BINARY_SIZE 16

/** @brief Characters of the canonical 8-4-4-4-12 form, terminator not counted.
 *
 *  A buffer for arnm_uuid_to_string() needs one more than this.
 */
#define ARNM_UUID_STRING_LENGTH 36

/**
 * @brief Parse the canonical 8-4-4-4-12 form into 16 bytes, over a length the caller already has.
 *
 * @ref arnm_uuid_from_string() for characters that are not a C string -- a column a database
 * driver handed over as pointer and length, a slice of a larger buffer. Exactly @p size
 * characters are read and no terminator is looked for, so the uuid does not have to be copied
 * out just to put a NUL behind it. A NUL among them is a character like any other: where a
 * separator or a hex digit belongs, it makes the string undecodable.
 *
 * @param[out] uuid        Expected to be @ref ARNM_UUID_BINARY_SIZE bytes. Set to all zeros
 *                         on ARNM_ERROR_DECODE_FAILED; a wrong @p size leaves it as the caller
 *                         had it -- the same as @ref arnm_uuid_from_string().
 * @param[in]  uuid_string Characters to read; not NULL. No terminator is required.
 * @param[in]  size        Characters in @p uuid_string: @ref ARNM_UUID_STRING_LENGTH.
 * @retval ARNM_SUCCESS             16 bytes written.
 * @retval ARNM_ERROR_NULL_POINTER  @p uuid or @p uuid_string is NULL.
 * @retval ARNM_ERROR_INVALID_PARAM @p size is not 36. Refused before anything is written.
 * @retval ARNM_ERROR_DECODE_FAILED A separator is missing or misplaced, or a character where
 *                                     a hex digit belongs is not one. @p uuid is zeroed.
 * @note Not constant time; see the warning on this group.
 * @whisper Thirty-six characters, counted by the one who holds them
 */
arnm_result arnm_uuid_from_string_with_known_size(
    uint8_t *uuid, const char *uuid_string, uint32_t size
);

/**
 * @brief Parse the canonical 8-4-4-4-12 form into 16 bytes.
 *
 * The layout is fixed, so nothing has to be discovered while reading: each byte is picked up
 * from the position the format assigns it, and the verdict settles once at the end rather than
 * at every digit.
 *
 * @ref arnm_uuid_from_string_with_known_size() over the length `strlen()` reports, for a caller
 * holding a plain C string. Everything that call promises holds here.
 *
 * @param[out] uuid        Expected to be @ref ARNM_UUID_BINARY_SIZE bytes. Set to all zeros
 *                         on ARNM_ERROR_DECODE_FAILED, so a caller that overlooks the result
 *                         code never reads half decoded bytes. A length that is wrong is caught
 *                         before any of it is written and leaves it as the caller had it.
 * @param[in]  uuid_string Expected to be exactly @ref ARNM_UUID_STRING_LENGTH characters long
 *                         plus its terminator, with the separators at index 8, 13, 18 and 23.
 *                         Both digit cases are accepted.
 * @retval ARNM_SUCCESS             16 bytes written.
 * @retval ARNM_ERROR_NULL_POINTER  @p uuid or @p uuid_string is NULL.
 * @retval ARNM_ERROR_INVALID_PARAM @p uuid_string is not 36 characters long. Refused before
 *                                     anything is written, so @p uuid is untouched.
 * @retval ARNM_ERROR_DECODE_FAILED A separator is missing or misplaced, or a character where
 *                                     a hex digit belongs is not one. @p uuid is zeroed.
 * @note Not constant time; see the warning on this group.
 * @whisper Thirty-six characters fold back into sixteen bytes
 */
static inline arnm_result arnm_uuid_from_string(uint8_t *uuid, const char *uuid_string) {
  if (!uuid || !uuid_string) { return ARNM_ERROR_NULL_POINTER; }
  // measured as size_t and compared before narrowing, so a longer string cannot wrap onto 36
  if (strlen(uuid_string) != ARNM_UUID_STRING_LENGTH) { return ARNM_ERROR_INVALID_PARAM; }
  return arnm_uuid_from_string_with_known_size(uuid, uuid_string, ARNM_UUID_STRING_LENGTH);
}

/**
 * @brief Write 16 bytes as the canonical 8-4-4-4-12 form.
 *
 * Each byte lands at its final position straight away, separators and terminator after it.
 * Nothing is validated: any 16 bytes are a uuid as far as this is concerned, and the version
 * and variant fields are the caller's business.
 *
 * @param[out] result_buffer Expected to hold @ref ARNM_UUID_STRING_LENGTH + 1 bytes,
 *                           terminator included; not NULL.
 * @param[in]  uuid          The 16 bytes to render; not NULL.
 * @note Not constant time; see the warning on this group.
 * @whisper Sixteen bytes settle into the shape the world reads them by
 */
void arnm_uuid_to_string(char *result_buffer, const uint8_t uuid[ARNM_UUID_BINARY_SIZE]);

/**
 * @}
 */

#ifdef __cplusplus
}
#endif

#endif // ARNM_CONVERTER_H
