/* BugSplat rings: the breadcrumb blob (BSB1) and the replay frame ring (BSR1).
 *
 * Self-contained C99: no dependency on the rest of the SDK, no allocation, no locks, no OS calls.
 * The caller owns the blob memory (64-byte aligned for BSB1, 4096 preferred for BSR1), keeps it at
 * one address while a crash handler may copy it, and serializes the calls that write to one blob.
 * A crash handler copies a blob raw at any time; readers validate it with the CRCs.
 *
 * Every slot carries a sequence number, odd while it is written and even once committed, and a
 * CRC-32 that covers the committed sequence number as well as the slot's other fields, so a copy
 * that caught one slot's old sequence number next to its new contents fails the check:
 *   BSB1 slot:      crc (slot bytes 4..7)  = CRC-32 of slot bytes 0..3 (seq) then bytes 8..used.
 *   BSR1 directory: crc (entry bytes 8..11) = CRC-32 of entry bytes 0..7 (seq, length), then
 *                   entry bytes 12..31 (width, height, capture time, reserved), then the payload.
 * A reader keeps a slot only when its seq is even and non-zero and its CRC matches. */
#ifndef BUGSPLAT_RING_H
#define BUGSPLAT_RING_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* CRC-32 (IEEE, as zlib's crc32). _update continues `crc`, a previous result (0 to start), over more bytes. */
uint32_t bugsplat_ring_crc32(const void* data, size_t size);
uint32_t bugsplat_ring_crc32_update(uint32_t crc, const void* data, size_t size);

/* ---- BSB1 breadcrumbs ---------------------------------------------------------------------- */

#define BSB1_HEADER_SIZE 128u
#define BSB1_LANE_ENTRY_SIZE 32u
#define BSB1_SLOT_HEADER_SIZE 40u
#define BSB1_MAX_LANES 4u
#define BSB1_MAX_SLOTS 4096u
#define BSB1_MIN_SLOT_SIZE 128u
#define BSB1_MAX_SLOT_SIZE 4096u
#define BSB1_MAX_TOTAL_SIZE (4u * 1024u * 1024u)
#define BSB1_MAX_CATEGORY 64u

#define BSB1_KIND_BREADCRUMBS 1u
#define BSB1_KIND_LOGS 2u

#define BSB1_LEVEL_DEBUG 0
#define BSB1_LEVEL_INFO 1
#define BSB1_LEVEL_WARNING 2
#define BSB1_LEVEL_ERROR 3
#define BSB1_LEVEL_FATAL 4

#define BSB1_FLAG_MESSAGE_TRUNCATED 0x01
#define BSB1_FLAG_DATA_DROPPED 0x02

#define BSB1_ERR_FULL (-3)

typedef struct bsb1_lane_config {
  uint32_t kind;
  uint32_t slot_count;
  uint32_t slot_size;
} bsb1_lane_config;

/* Bytes needed for a blob with these lanes, or 0 if the configuration is not allowed. */
size_t bsb1_size(const bsb1_lane_config* lanes, uint32_t lane_count);

/* Writes the header and lane table and zeroes every slot. Returns 0 on success. */
int bsb1_init(void* blob, size_t size, const bsb1_lane_config* lanes, uint32_t lane_count,
              int64_t session_start_us, const char* sdk, const char* sdk_version,
              const uint8_t session_id[16]);

/* Adds one entry to lane `lane_index`. Lengths are in bytes; text need not be NUL-terminated.
 * `collapse` non-zero folds an entry equal to the lane's latest one into it; its repeat count stops
 * at 0xFFFFFFFF. Returns 0 when written, 1 when folded into the previous entry, BSB1_ERR_FULL once
 * the lane has had 2^31 - 1 entries and a sequence number would wrap (nothing changes; folding
 * still works), other negative values on error. */
int bsb1_add(void* blob, uint32_t lane_index, int64_t time_us, uint8_t level,
             const char* category, size_t category_len,
             const char* message, size_t message_len,
             const char* data_json, size_t data_len, int collapse);

/* Re-adds the committed entries of every lane of `src` to the first lane of `dst` with the same
 * kind, oldest first, keeping their times, repeat counts and flags. A smaller destination keeps
 * the newest entries; a smaller slot cuts text as bsb1_add does. Both blobs must be initialized.
 * Returns the number of entries copied, or negative on error. */
int bsb1_copy_entries(void* dst, const void* src);

/* ---- BSR1 replay frames ---------------------------------------------------------------------- */

#define BSR1_HEADER_SIZE 128u
#define BSR1_ENTRY_SIZE 32u
#define BSR1_MAX_SLOTS 120u
#define BSR1_MIN_SLOT_CAPACITY 4096u
#define BSR1_MAX_SLOT_CAPACITY (1024u * 1024u)
#define BSR1_MAX_TOTAL_SIZE (16u * 1024u * 1024u)
#define BSR1_CONTENT_JPEG 1u

#define BSR1_ERR_INVALID (-1)
#define BSR1_ERR_TOO_LARGE (-2)
#define BSR1_ERR_FULL (-3)

/* Bytes needed for a ring of this geometry, or 0 if it is not allowed. */
size_t bsr1_size(uint32_t slot_count, uint32_t slot_capacity);

/* Writes the header and zeroes the directory and every slot. Returns 0 on success. */
int bsr1_init(void* blob, size_t size, uint32_t slot_count, uint32_t slot_capacity, uint32_t interval_ms,
              uint16_t max_width, uint16_t max_height, int64_t session_start_us, const char* sdk,
              const char* sdk_version, const uint8_t session_id[16]);

/* Stores the next frame in the oldest slot. Returns 0 on success, BSR1_ERR_TOO_LARGE when the
 * frame is larger than a slot (nothing changes), BSR1_ERR_FULL once 2^31 - 1 frames have been
 * written and a sequence number would wrap (nothing changes), BSR1_ERR_INVALID for bad arguments. */
int bsr1_add_frame(void* blob, const void* frame, size_t length, uint16_t width, uint16_t height,
                   int64_t capture_time_us);

#ifdef __cplusplus
}
#endif

#endif
