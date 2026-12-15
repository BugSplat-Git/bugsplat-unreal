#include "bugsplat_ring.h"

#include <string.h>

#if defined(__GNUC__) || defined(__clang__)
#define BSR1_STORE_SEQ_BEGIN(ptr, value)               \
  do {                                                 \
    __atomic_store_n((ptr), (value), __ATOMIC_RELAXED); \
    __atomic_thread_fence(__ATOMIC_RELEASE);           \
  } while (0)
#define BSR1_STORE_SEQ_END(ptr, value) __atomic_store_n((ptr), (value), __ATOMIC_RELEASE)
#elif defined(_MSC_VER)
#include <intrin.h>
#define BSR1_STORE_SEQ_BEGIN(ptr, value) _InterlockedExchange((volatile long*)(ptr), (long)(value))
#define BSR1_STORE_SEQ_END(ptr, value) _InterlockedExchange((volatile long*)(ptr), (long)(value))
#else
#error "bugsplat_ring needs GCC/Clang atomics or MSVC intrinsics"
#endif

static void put_u16(uint8_t* p, uint16_t v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
}

static void put_u32(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16);
  p[3] = (uint8_t)(v >> 24);
}

static void put_i64(uint8_t* p, int64_t v) {
  uint64_t u = (uint64_t)v;
  int i;
  for (i = 0; i < 8; ++i) p[i] = (uint8_t)(u >> (8 * i));
}

static uint32_t get_u32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t data_offset_for(uint32_t slot_count) {
  return (BSR1_HEADER_SIZE + BSR1_ENTRY_SIZE * slot_count + 4095u) / 4096u * 4096u;
}

size_t bsr1_size(uint32_t slot_count, uint32_t slot_capacity) {
  size_t total;
  if (slot_count < 1u || slot_count > BSR1_MAX_SLOTS) return 0;
  if (slot_capacity < BSR1_MIN_SLOT_CAPACITY || slot_capacity > BSR1_MAX_SLOT_CAPACITY || slot_capacity % 64u != 0u)
    return 0;
  total = (size_t)data_offset_for(slot_count) + (size_t)slot_count * slot_capacity;
  return total <= BSR1_MAX_TOTAL_SIZE ? total : 0;
}

static void put_padded(uint8_t* dst, const char* text, size_t width) {
  size_t len = text ? strlen(text) : 0;
  if (len > width) len = width;
  memset(dst, 0, width);
  if (len) memcpy(dst, text, len);
}

int bsr1_init(void* blob, size_t size, uint32_t slot_count, uint32_t slot_capacity, uint32_t interval_ms,
              uint16_t max_width, uint16_t max_height, int64_t session_start_us, const char* sdk,
              const char* sdk_version, const uint8_t session_id[16]) {
  size_t total = bsr1_size(slot_count, slot_capacity);
  uint8_t* b = (uint8_t*)blob;
  if (!blob || total == 0 || size < total) return BSR1_ERR_INVALID;

  memset(b, 0, total);
  memcpy(b, "BSREPLAY", 8);
  put_u16(b + 8, 1);
  put_u16(b + 10, 0);
  put_u32(b + 12, BSR1_HEADER_SIZE);
  put_u32(b + 16, slot_count);
  put_u32(b + 20, slot_capacity);
  put_u32(b + 24, BSR1_HEADER_SIZE);
  put_u32(b + 28, BSR1_ENTRY_SIZE);
  put_u32(b + 32, data_offset_for(slot_count));
  put_u32(b + 36, (uint32_t)total);
  put_u32(b + 40, BSR1_CONTENT_JPEG);
  put_u32(b + 44, interval_ms);
  put_u16(b + 48, max_width);
  put_u16(b + 50, max_height);
  put_i64(b + 56, session_start_us);
  put_padded(b + 64, sdk, 16);
  put_padded(b + 80, sdk_version, 16);
  if (session_id) memcpy(b + 96, session_id, 16);
  put_u32(b + 124, bugsplat_ring_crc32(b, 124));
  return 0;
}

int bsr1_add_frame(void* blob, const void* frame, size_t length, uint16_t width, uint16_t height,
                   int64_t capture_time_us) {
  uint8_t* b = (uint8_t*)blob;
  uint32_t slot_count, capacity, data_offset, last = 0, k, s, old_length, i;
  uint8_t* entry;
  uint8_t* payload;
  uint32_t* seq;
  uint8_t next[BSR1_ENTRY_SIZE];
  uint32_t crc;
  if (!b || !frame || length == 0 || memcmp(b, "BSREPLAY", 8) != 0) return BSR1_ERR_INVALID;
  slot_count = get_u32(b + 16);
  capacity = get_u32(b + 20);
  data_offset = get_u32(b + 32);
  if (slot_count < 1u || slot_count > BSR1_MAX_SLOTS) return BSR1_ERR_INVALID;
  if (length > capacity) return BSR1_ERR_TOO_LARGE;

  for (i = 0; i < slot_count; ++i) {
    uint32_t number = (get_u32(b + BSR1_HEADER_SIZE + BSR1_ENTRY_SIZE * i) + 1u) / 2u;
    if (number > last) last = number;
  }
  /* The committed sequence k * 2 must stay above zero, so frame numbers stop at 2^31 - 1. */
  if (last >= 0x7FFFFFFFu) return BSR1_ERR_FULL;
  k = last + 1u;
  s = (k - 1u) % slot_count;
  entry = b + BSR1_HEADER_SIZE + BSR1_ENTRY_SIZE * s;
  payload = b + data_offset + (size_t)s * capacity;
  seq = (uint32_t*)entry;
  old_length = get_u32(entry + 4);
  if (old_length > capacity) old_length = capacity;

  /* The entry as it reads once committed. Its CRC covers bytes 0..7 (the even seq and the length),
     bytes 12..31 and the payload, so a copy pairing the old seq with the new frame fails it. */
  memset(next, 0, sizeof next);
  put_u32(next + 0, k * 2u);
  put_u32(next + 4, (uint32_t)length);
  put_u16(next + 12, width);
  put_u16(next + 14, height);
  put_i64(next + 16, capture_time_us);
  crc = bugsplat_ring_crc32(next, 8);
  crc = bugsplat_ring_crc32_update(crc, next + 12, BSR1_ENTRY_SIZE - 12u);
  put_u32(next + 8, bugsplat_ring_crc32_update(crc, frame, length));

  BSR1_STORE_SEQ_BEGIN(seq, k * 2u - 1u);
  memcpy(payload, frame, length);
  if (old_length > length) memset(payload + length, 0, old_length - length);
  memcpy(entry + 4, next + 4, BSR1_ENTRY_SIZE - 4u);
  BSR1_STORE_SEQ_END(seq, k * 2u);
  return 0;
}
