#include "bugsplat_ring.h"

#include <string.h>

#if defined(__GNUC__) || defined(__clang__)
#define BSB1_STORE_SEQ_BEGIN(ptr, value)               \
  do {                                                 \
    __atomic_store_n((ptr), (value), __ATOMIC_RELAXED); \
    __atomic_thread_fence(__ATOMIC_RELEASE);           \
  } while (0)
#define BSB1_STORE_SEQ_END(ptr, value) __atomic_store_n((ptr), (value), __ATOMIC_RELEASE)
#elif defined(_MSC_VER)
#include <intrin.h>
#define BSB1_STORE_SEQ_BEGIN(ptr, value) _InterlockedExchange((volatile long*)(ptr), (long)(value))
#define BSB1_STORE_SEQ_END(ptr, value) _InterlockedExchange((volatile long*)(ptr), (long)(value))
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

static uint16_t get_u16(const uint8_t* p) {
  return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t get_u32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int64_t get_i64(const uint8_t* p) {
  uint64_t u = 0;
  int i;
  for (i = 7; i >= 0; --i) u = (u << 8) | p[i];
  return (int64_t)u;
}

uint32_t bugsplat_ring_crc32_update(uint32_t crc, const void* data, size_t size) {
  static const uint32_t nibble[16] = {
      0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
      0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
  const uint8_t* p = (const uint8_t*)data;
  size_t i;
  crc ^= 0xFFFFFFFFu;
  for (i = 0; i < size; ++i) {
    crc ^= p[i];
    crc = (crc >> 4) ^ nibble[crc & 15u];
    crc = (crc >> 4) ^ nibble[crc & 15u];
  }
  return crc ^ 0xFFFFFFFFu;
}

uint32_t bugsplat_ring_crc32(const void* data, size_t size) {
  return bugsplat_ring_crc32_update(0, data, size);
}

/* A slot's CRC: its committed (even) seq, then bytes 8..used. */
static uint32_t slot_crc(uint32_t seq, const uint8_t* slot, size_t used) {
  uint8_t s[4];
  put_u32(s, seq);
  return bugsplat_ring_crc32_update(bugsplat_ring_crc32(s, 4), slot + 8, used - 8);
}

static uint32_t align_up(uint32_t value, uint32_t alignment) {
  return (value + alignment - 1u) / alignment * alignment;
}

static int lane_allowed(const bsb1_lane_config* lane) {
  return lane->slot_count >= 1u && lane->slot_count <= BSB1_MAX_SLOTS && lane->slot_size >= BSB1_MIN_SLOT_SIZE &&
         lane->slot_size <= BSB1_MAX_SLOT_SIZE && lane->slot_size % 64u == 0u;
}

size_t bsb1_size(const bsb1_lane_config* lanes, uint32_t lane_count) {
  size_t total;
  uint32_t i;
  if (!lanes || lane_count < 1u || lane_count > BSB1_MAX_LANES) return 0;
  total = align_up(BSB1_HEADER_SIZE + BSB1_LANE_ENTRY_SIZE * lane_count, 64u);
  for (i = 0; i < lane_count; ++i) {
    if (!lane_allowed(&lanes[i])) return 0;
    total += (size_t)lanes[i].slot_count * lanes[i].slot_size;
  }
  return total <= BSB1_MAX_TOTAL_SIZE ? total : 0;
}

static void put_padded(uint8_t* dst, const char* text, size_t width) {
  size_t len = text ? strlen(text) : 0;
  if (len > width) len = width;
  memset(dst, 0, width);
  if (len) memcpy(dst, text, len);
}

int bsb1_init(void* blob, size_t size, const bsb1_lane_config* lanes, uint32_t lane_count,
              int64_t session_start_us, const char* sdk, const char* sdk_version,
              const uint8_t session_id[16]) {
  size_t total = bsb1_size(lanes, lane_count);
  uint8_t* b = (uint8_t*)blob;
  uint32_t offset;
  uint32_t i;
  if (!blob || total == 0 || size < total) return -1;

  memset(b, 0, total);
  memcpy(b, "BSCRUMBS", 8);
  put_u16(b + 8, 1);
  put_u16(b + 10, 0);
  put_u32(b + 12, BSB1_HEADER_SIZE);
  put_u32(b + 16, lane_count);
  put_u32(b + 20, BSB1_HEADER_SIZE);
  put_u32(b + 24, BSB1_LANE_ENTRY_SIZE);
  put_u32(b + 28, (uint32_t)total);
  put_i64(b + 32, session_start_us);
  put_padded(b + 40, sdk, 16);
  put_padded(b + 56, sdk_version, 16);
  if (session_id) memcpy(b + 72, session_id, 16);
  put_u32(b + 124, bugsplat_ring_crc32(b, 124));

  offset = align_up(BSB1_HEADER_SIZE + BSB1_LANE_ENTRY_SIZE * lane_count, 64u);
  for (i = 0; i < lane_count; ++i) {
    uint8_t* entry = b + BSB1_HEADER_SIZE + BSB1_LANE_ENTRY_SIZE * i;
    put_u32(entry + 0, lanes[i].kind);
    put_u32(entry + 4, lanes[i].slot_count);
    put_u32(entry + 8, lanes[i].slot_size);
    put_u32(entry + 12, offset);
    put_u32(entry + 16, bugsplat_ring_crc32(entry, 16));
    offset += lanes[i].slot_count * lanes[i].slot_size;
  }
  return 0;
}

static size_t utf8_cut(const char* text, size_t len, size_t max) {
  size_t cut;
  if (len <= max) return len;
  cut = max;
  while (cut > 0 && ((uint8_t)text[cut] & 0xC0u) == 0x80u) --cut;
  return cut;
}

static int same_entry(const uint8_t* slot, uint8_t level, const char* category, size_t category_len,
                      const char* message, size_t message_len, const char* data, size_t data_len,
                      uint8_t flags) {
  const uint8_t* text = slot + BSB1_SLOT_HEADER_SIZE;
  if (slot[28] != level || slot[29] != flags) return 0;
  if (get_u16(slot + 30) != category_len || get_u16(slot + 32) != message_len ||
      get_u16(slot + 34) != data_len)
    return 0;
  return (category_len == 0 || memcmp(text, category, category_len) == 0) &&
         (message_len == 0 || memcmp(text + category_len, message, message_len) == 0) &&
         (data_len == 0 || memcmp(text + category_len + message_len, data, data_len) == 0);
}

typedef struct entry_in {
  int64_t time_us;
  int64_t last_time_us;
  uint32_t repeat;
  uint8_t level;
  uint8_t flags;
  const char* category;
  size_t category_len;
  const char* message;
  size_t message_len;
  const char* data;
  size_t data_len;
} entry_in;

static int write_entry(uint8_t* b, uint32_t lane_index, entry_in in, int collapse) {
  uint8_t* lane = b + BSB1_HEADER_SIZE + BSB1_LANE_ENTRY_SIZE * lane_index;
  uint32_t slot_count = get_u32(lane + 4);
  uint32_t slot_size = get_u32(lane + 8);
  uint8_t* slots = b + get_u32(lane + 12);
  uint32_t written = get_u32(lane + 20);
  uint8_t flags = in.flags;
  int cut = 0;
  size_t category_len = in.category ? in.category_len : 0;
  size_t message_len = in.message ? in.message_len : 0;
  size_t data_len = in.data ? in.data_len : 0;
  size_t room, stored_message, used;
  uint32_t k;
  uint8_t* slot;
  uint32_t* seq;
  uint8_t* text;

  if (category_len > BSB1_MAX_CATEGORY) {
    category_len = utf8_cut(in.category, category_len, BSB1_MAX_CATEGORY);
    cut = 1;
  }
  room = slot_size - BSB1_SLOT_HEADER_SIZE - category_len;
  stored_message = utf8_cut(in.message, message_len, room);
  if (stored_message < message_len) flags |= BSB1_FLAG_MESSAGE_TRUNCATED;
  room -= stored_message;
  if (data_len > 0 && ((flags & BSB1_FLAG_MESSAGE_TRUNCATED) || data_len > room)) {
    data_len = 0;
    flags |= BSB1_FLAG_DATA_DROPPED;
  }
  used = BSB1_SLOT_HEADER_SIZE + category_len + stored_message + data_len;

  /* Only whole entries fold: one that lost text compares equal to others that differ in what was
     lost. The previous entry's category may have been cut without a flag, so one that long is not
     folded into either. */
  if (collapse && written > 0 && !cut && flags == 0) {
    uint8_t* last = slots + (size_t)((written - 1u) % slot_count) * slot_size;
    uint32_t* last_seq = (uint32_t*)last;
    if (*last_seq == written * 2u && get_u16(last + 30) + 3u < BSB1_MAX_CATEGORY && same_entry(last, in.level, in.category, category_len, in.message,
                                                stored_message, in.data, data_len, flags)) {
      BSB1_STORE_SEQ_BEGIN(last_seq, written * 2u - 1u);
      put_i64(last + 16, in.last_time_us);
      /* Saturates: readers drop an entry whose count wrapped to 0. */
      if (get_u32(last + 24) != 0xFFFFFFFFu) put_u32(last + 24, get_u32(last + 24) + 1u);
      put_u32(last + 4, slot_crc(written * 2u, last, used));
      BSB1_STORE_SEQ_END(last_seq, written * 2u);
      return 1;
    }
  }

  /* The committed sequence k * 2 must stay above zero, so entry numbers stop at 2^31 - 1. */
  if (written >= 0x7FFFFFFFu) return BSB1_ERR_FULL;
  k = written + 1u;
  slot = slots + (size_t)((k - 1u) % slot_count) * slot_size;
  seq = (uint32_t*)slot;
  BSB1_STORE_SEQ_BEGIN(seq, k * 2u - 1u);

  put_i64(slot + 8, in.time_us);
  put_i64(slot + 16, in.last_time_us);
  put_u32(slot + 24, in.repeat);
  slot[28] = in.level;
  slot[29] = flags;
  put_u16(slot + 30, (uint16_t)category_len);
  put_u16(slot + 32, (uint16_t)stored_message);
  put_u16(slot + 34, (uint16_t)data_len);
  put_u32(slot + 36, 0);
  text = slot + BSB1_SLOT_HEADER_SIZE;
  if (category_len) memcpy(text, in.category, category_len);
  if (stored_message) memcpy(text + category_len, in.message, stored_message);
  if (data_len) memcpy(text + category_len + stored_message, in.data, data_len);
  memset(slot + used, 0, slot_size - used);
  put_u32(slot + 4, slot_crc(k * 2u, slot, used));

  BSB1_STORE_SEQ_END(seq, k * 2u);
  /* One aligned store, so a crash mid-update never leaves a counter a reader could take for an empty lane. */
  BSB1_STORE_SEQ_END((uint32_t*)(lane + 20), k);
  return 0;
}

int bsb1_add(void* blob, uint32_t lane_index, int64_t time_us, uint8_t level,
             const char* category, size_t category_len,
             const char* message, size_t message_len,
             const char* data_json, size_t data_len, int collapse) {
  uint8_t* b = (uint8_t*)blob;
  entry_in in;
  if (!b || lane_index >= get_u32(b + 16) || level > BSB1_LEVEL_FATAL) return -1;
  in.time_us = time_us;
  in.last_time_us = time_us;
  in.repeat = 1;
  in.level = level;
  in.flags = 0;
  in.category = category;
  in.category_len = category_len;
  in.message = message;
  in.message_len = message_len;
  in.data = data_json;
  in.data_len = data_len;
  return write_entry(b, lane_index, in, collapse);
}

int bsb1_copy_entries(void* dst, const void* src) {
  uint8_t* d = (uint8_t*)dst;
  const uint8_t* s = (const uint8_t*)src;
  uint32_t dst_lanes, src_lanes, i, j;
  int copied = 0;
  if (!d || !s || memcmp(d, "BSCRUMBS", 8) != 0 || memcmp(s, "BSCRUMBS", 8) != 0) return -1;
  dst_lanes = get_u32(d + 16);
  src_lanes = get_u32(s + 16);
  if (dst_lanes > BSB1_MAX_LANES || src_lanes > BSB1_MAX_LANES) return -1;
  /* Every source lane goes to the first destination lane of its kind. */
  for (j = 0; j < src_lanes; ++j) {
    const uint8_t* lane = s + BSB1_HEADER_SIZE + BSB1_LANE_ENTRY_SIZE * j;
    uint32_t kind = get_u32(lane);
    for (i = 0; i < dst_lanes; ++i) {
      uint32_t dst_count = get_u32(d + BSB1_HEADER_SIZE + BSB1_LANE_ENTRY_SIZE * i + 4);
      uint32_t slot_count = get_u32(lane + 4);
      uint32_t slot_size = get_u32(lane + 8);
      const uint8_t* slots = s + get_u32(lane + 12);
      uint32_t written = get_u32(lane + 20);
      uint32_t first = 1u;
      uint32_t k;
      size_t used;
      if (get_u32(d + BSB1_HEADER_SIZE + BSB1_LANE_ENTRY_SIZE * i) != kind) continue;
      if (written > slot_count) first = written - slot_count + 1u;
      if (written - first + 1u > dst_count) first = written - dst_count + 1u;
      for (k = first; written > 0 && k <= written; ++k) {
        const uint8_t* slot = slots + (size_t)((k - 1u) % slot_count) * slot_size;
        const char* text = (const char*)(slot + BSB1_SLOT_HEADER_SIZE);
        entry_in in;
        if (get_u32(slot) != k * 2u) continue;
        in.time_us = get_i64(slot + 8);
        in.last_time_us = get_i64(slot + 16);
        in.repeat = get_u32(slot + 24);
        in.level = slot[28];
        in.flags = slot[29];
        in.category_len = get_u16(slot + 30);
        in.message_len = get_u16(slot + 32);
        in.data_len = get_u16(slot + 34);
        in.category = text;
        in.message = text + in.category_len;
        in.data = text + in.category_len + in.message_len;
        used = BSB1_SLOT_HEADER_SIZE + in.category_len + in.message_len + in.data_len;
        if (in.level > BSB1_LEVEL_FATAL || used > slot_size || slot_crc(k * 2u, slot, used) != get_u32(slot + 4)) continue;
        if (write_entry(d, i, in, 0) == 0) ++copied;
      }
      break;
    }
  }
  return copied;
}
