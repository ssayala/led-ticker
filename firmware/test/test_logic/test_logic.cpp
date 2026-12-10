#include <unity.h>
#include <string.h>
#include <time.h>

#include "logic.h"

// ---------------------------------------------------------------------------
// parseModePayload
// ---------------------------------------------------------------------------
void test_mode_all(void) {
  TEST_ASSERT_EQUAL_UINT8(MASK_ALL, parseModePayload("all"));
}
void test_mode_none(void) {
  TEST_ASSERT_EQUAL_UINT8(MASK_NONE_REQUEST, parseModePayload("none"));
}
void test_mode_single(void) {
  TEST_ASSERT_EQUAL_UINT8(BIT_STOCKS, parseModePayload("stocks"));
  TEST_ASSERT_EQUAL_UINT8(BIT_WEATHER, parseModePayload("weather"));
  TEST_ASSERT_EQUAL_UINT8(BIT_CLOCK, parseModePayload("clock"));
}
void test_mode_csv(void) {
  TEST_ASSERT_EQUAL_UINT8(BIT_STOCKS | BIT_WEATHER,
                          parseModePayload("stocks,weather"));
  TEST_ASSERT_EQUAL_UINT8(MASK_ALL, parseModePayload("stocks,weather,clock"));
}
void test_mode_csv_with_spaces(void) {
  TEST_ASSERT_EQUAL_UINT8(BIT_STOCKS | BIT_CLOCK,
                          parseModePayload("stocks, clock"));
  TEST_ASSERT_EQUAL_UINT8(BIT_WEATHER, parseModePayload("  weather  "));
}
void test_mode_unknown_token_rejects_whole(void) {
  TEST_ASSERT_EQUAL_UINT8(0, parseModePayload("bogus"));
  TEST_ASSERT_EQUAL_UINT8(0, parseModePayload("stocks,bogus"));
}
void test_mode_empty(void) {
  TEST_ASSERT_EQUAL_UINT8(0, parseModePayload(""));
}

// ---------------------------------------------------------------------------
// parseLocation
// ---------------------------------------------------------------------------
void test_loc_valid(void) {
  ResolvedLocation r;
  TEST_ASSERT_TRUE(parseLocation("37.7749,-122.4194,SF", r));
  TEST_ASSERT_TRUE(r.ok);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 37.7749f, r.lat);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -122.4194f, r.lon);
  TEST_ASSERT_EQUAL_STRING("SF", r.name);
}
void test_loc_label_keeps_spaces(void) {
  ResolvedLocation r;
  TEST_ASSERT_TRUE(parseLocation("51.5,-0.12,New York City", r));
  TEST_ASSERT_EQUAL_STRING("New York City", r.name);
}
void test_loc_missing_second_comma(void) {
  ResolvedLocation r;
  TEST_ASSERT_FALSE(parseLocation("37.77,-122.42", r));
  TEST_ASSERT_FALSE(r.ok);
}
void test_loc_no_comma(void) {
  ResolvedLocation r;
  TEST_ASSERT_FALSE(parseLocation("garbage", r));
}
void test_loc_empty_label(void) {
  ResolvedLocation r;
  TEST_ASSERT_FALSE(parseLocation("37.77,-122.42,", r));
}
void test_loc_non_numeric(void) {
  ResolvedLocation r;
  TEST_ASSERT_FALSE(parseLocation("abc,0,X", r));
}
void test_loc_out_of_range(void) {
  ResolvedLocation r;
  TEST_ASSERT_FALSE(parseLocation("91.0,0,X", r));    // lat > 90
  TEST_ASSERT_FALSE(parseLocation("0,181,X", r));     // lon > 180
  TEST_ASSERT_FALSE(parseLocation("-90.1,0,X", r));   // lat < -90
}
void test_loc_label_truncated(void) {
  ResolvedLocation r;
  // 30-char label is clamped to MAX_LOC_NAME_LEN-1 (23) chars.
  TEST_ASSERT_TRUE(parseLocation("0,0,ABCDEFGHIJKLMNOPQRSTUVWXYZ0123", r));
  TEST_ASSERT_EQUAL_UINT(MAX_LOC_NAME_LEN - 1, strlen(r.name));
}

// ---------------------------------------------------------------------------
// usEasternInDst — build a proper UTC tm (with tm_wday) via timegm.
// ---------------------------------------------------------------------------
static struct tm utc(int year, int mon1, int mday, int hour, int min) {
  struct tm t = {};
  t.tm_year = year - 1900;
  t.tm_mon = mon1 - 1;
  t.tm_mday = mday;
  t.tm_hour = hour;
  t.tm_min = min;
  time_t e = timegm(&t);
  struct tm out;
  gmtime_r(&e, &out);
  return out;
}

void test_dst_winter_false(void) {
  TEST_ASSERT_FALSE(usEasternInDst(utc(2026, 1, 15, 12, 0)));
  TEST_ASSERT_FALSE(usEasternInDst(utc(2026, 12, 15, 12, 0)));
}
void test_dst_summer_true(void) {
  TEST_ASSERT_TRUE(usEasternInDst(utc(2026, 7, 15, 12, 0)));
}
void test_dst_march_start_boundary(void) {
  // 2026: DST starts Sun Mar 8 at 02:00 EST == 07:00 UTC.
  TEST_ASSERT_FALSE(usEasternInDst(utc(2026, 3, 7, 23, 0)));   // Sat, day before
  TEST_ASSERT_FALSE(usEasternInDst(utc(2026, 3, 8, 6, 59)));   // before 07:00 UTC
  TEST_ASSERT_TRUE(usEasternInDst(utc(2026, 3, 8, 7, 0)));     // at the switch
  TEST_ASSERT_TRUE(usEasternInDst(utc(2026, 3, 9, 0, 0)));     // Mon, day after
}
void test_dst_november_end_boundary(void) {
  // 2026: DST ends Sun Nov 1 at 02:00 EDT == 06:00 UTC.
  TEST_ASSERT_TRUE(usEasternInDst(utc(2026, 10, 31, 23, 0)));  // day before
  TEST_ASSERT_TRUE(usEasternInDst(utc(2026, 11, 1, 5, 59)));   // before 06:00 UTC
  TEST_ASSERT_FALSE(usEasternInDst(utc(2026, 11, 1, 6, 0)));   // at the switch
  TEST_ASSERT_FALSE(usEasternInDst(utc(2026, 11, 2, 0, 0)));   // day after
}

// ---------------------------------------------------------------------------
// nextBit — cyclic rotation order
// ---------------------------------------------------------------------------
void test_next_bit_cycle(void) {
  TEST_ASSERT_EQUAL_UINT8(BIT_WEATHER, nextBit(BIT_STOCKS));
  TEST_ASSERT_EQUAL_UINT8(BIT_CLOCK, nextBit(BIT_WEATHER));
  TEST_ASSERT_EQUAL_UINT8(BIT_STOCKS, nextBit(BIT_CLOCK));
}

// ---------------------------------------------------------------------------
// formatModeName — inverse of parseModePayload
// ---------------------------------------------------------------------------
void test_format_setup(void) {
  char buf[64];
  formatModeName(buf, sizeof(buf), BIT_STOCKS, true);  // mask ignored when setup
  TEST_ASSERT_EQUAL_STRING("setup", buf);
}
void test_format_named_masks(void) {
  char buf[64];
  formatModeName(buf, sizeof(buf), 0, false);
  TEST_ASSERT_EQUAL_STRING("none", buf);
  formatModeName(buf, sizeof(buf), MASK_ALL, false);
  TEST_ASSERT_EQUAL_STRING("all", buf);
}
void test_format_subset_order(void) {
  char buf[64];
  formatModeName(buf, sizeof(buf), BIT_STOCKS | BIT_CLOCK, false);
  TEST_ASSERT_EQUAL_STRING("stocks,clock", buf);
}
void test_format_parse_roundtrip(void) {
  // Every non-empty subset survives format -> parse unchanged. The empty mask
  // formats to "none", which parses back to the MASK_NONE_REQUEST sentinel (not
  // 0) by design so applyPendingMode can tell "none" from invalid input.
  for (uint8_t mask = 0; mask <= MASK_ALL; mask++) {
    if (mask & ~MASK_ALL) continue;  // skip masks with reserved bits set
    char buf[64];
    formatModeName(buf, sizeof(buf), mask, false);
    uint8_t expected = (mask == 0) ? MASK_NONE_REQUEST : mask;
    TEST_ASSERT_EQUAL_UINT8(expected, parseModePayload(buf));
  }
}

// ---------------------------------------------------------------------------
// isMarketOpenAt — weekday 09:30-16:00 US Eastern, DST-aware
// ---------------------------------------------------------------------------
static time_t utcEpoch(int year, int mon1, int mday, int hour, int min) {
  struct tm t = {};
  t.tm_year = year - 1900;
  t.tm_mon = mon1 - 1;
  t.tm_mday = mday;
  t.tm_hour = hour;
  t.tm_min = min;
  return timegm(&t);
}

void test_market_weekday_open_dst(void) {
  // Wed Jul 15 2026, 14:00 UTC == 10:00 EDT — open.
  TEST_ASSERT_TRUE(isMarketOpenAt(utcEpoch(2026, 7, 15, 14, 0)));
}
void test_market_open_close_edges_dst(void) {
  // EDT = UTC-4: open 13:30 UTC, close 20:00 UTC.
  TEST_ASSERT_FALSE(isMarketOpenAt(utcEpoch(2026, 7, 15, 13, 29)));
  TEST_ASSERT_TRUE(isMarketOpenAt(utcEpoch(2026, 7, 15, 13, 30)));
  TEST_ASSERT_TRUE(isMarketOpenAt(utcEpoch(2026, 7, 15, 19, 59)));
  TEST_ASSERT_FALSE(isMarketOpenAt(utcEpoch(2026, 7, 15, 20, 0)));
}
void test_market_open_edge_standard_time(void) {
  // EST = UTC-5: open 14:30 UTC. Wed Jan 14 2026.
  TEST_ASSERT_FALSE(isMarketOpenAt(utcEpoch(2026, 1, 14, 14, 29)));
  TEST_ASSERT_TRUE(isMarketOpenAt(utcEpoch(2026, 1, 14, 14, 30)));
}
void test_market_weekend_closed(void) {
  // Sat Jul 18 / Sun Jul 19 2026 midday — closed regardless of hour.
  TEST_ASSERT_FALSE(isMarketOpenAt(utcEpoch(2026, 7, 18, 15, 0)));
  TEST_ASSERT_FALSE(isMarketOpenAt(utcEpoch(2026, 7, 19, 15, 0)));
}

// ---------------------------------------------------------------------------
// shouldFetchStocks — args: (force, marketOpen, haveData, marketWasOpen)
// ---------------------------------------------------------------------------
void test_fetch_in_session(void) {
  // Market open: always fetch, regardless of prior state.
  TEST_ASSERT_TRUE(shouldFetchStocks(false, true, true, true));
  TEST_ASSERT_TRUE(shouldFetchStocks(false, true, true, false));
}
void test_fetch_cold_boot_offhours(void) {
  // No data yet: fetch even with the market closed (e.g. weekend cold boot).
  TEST_ASSERT_TRUE(shouldFetchStocks(false, false, false, false));
}
void test_fetch_force_when_closed(void) {
  // Config change / explicit refresh overrides the closed-market skip.
  TEST_ASSERT_TRUE(shouldFetchStocks(true, false, true, false));
}
void test_fetch_close_transition(void) {
  // Just closed (was open, now closed) with data: fetch once to grab the close.
  TEST_ASSERT_TRUE(shouldFetchStocks(false, false, true, true));
}
void test_fetch_skip_when_settled_closed(void) {
  // Already closed on the prior tick, data in hand: skip, hold last prices.
  TEST_ASSERT_FALSE(shouldFetchStocks(false, false, true, false));
}

void setUp(void) {}
void tearDown(void) {}

// ---------------------------------------------------------------------------
// rotateFontForVertical
// ---------------------------------------------------------------------------
// Font covering codes 0x20..0x23: zero-width, blank (space), an "L", a dot.
//   'L' (3 cols, rows 0-4): col0 = rows 0..4, cols 1-2 = row 4 only.
//   '.' (1 col, row 6 only).
static const uint8_t kFont[] = {
    'F', 2, 0x00, 0x20, 0x00, 0x23, 8,
    0,                      // 0x20 zero-width
    2, 0x00, 0x00,          // 0x21 blank
    3, 0x1F, 0x10, 0x10,    // 0x22 'L'
    1, 0x40,                // 0x23 '.'
};

void test_rotate_rejects_non_v2(void) {
  uint8_t src[] = {'F', 1, 0x20, 0x20, 8, 0};
  uint8_t dst[64];
  TEST_ASSERT_EQUAL_UINT32(0, rotateFontForVertical(src, dst, sizeof(dst)));
}

void test_rotate_rejects_small_dst(void) {
  uint8_t dst[10];
  TEST_ASSERT_EQUAL_UINT32(0, rotateFontForVertical(kFont, dst, sizeof(dst)));
}

void test_rotate_layout(void) {
  uint8_t dst[64];
  size_t n = rotateFontForVertical(kFont, dst, sizeof(dst));
  // header + zero-width(1) + blank(1+2) + L(1+5) + dot(1+1)
  TEST_ASSERT_EQUAL_UINT32(7 + 1 + 3 + 6 + 2, n);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(kFont, dst, 7);  // header preserved

  const uint8_t* g = dst + 7;
  TEST_ASSERT_EQUAL_UINT8(0, g[0]);  // zero-width stays zero-width
  g += 1;
  TEST_ASSERT_EQUAL_UINT8(VERTICAL_BLANK_ROWS, g[0]);
  TEST_ASSERT_EQUAL_UINT8(0, g[1]);
  TEST_ASSERT_EQUAL_UINT8(0, g[2]);
  g += 3;

  // 'L' is 5 rows tall -> 5 output cols. 3 px wide, padded by 2 -> old
  // columns 0,1,2 land on bits 5,4,3. Rows 0-3: only col0 lit; row 4: all.
  TEST_ASSERT_EQUAL_UINT8(5, g[0]);
  for (int r = 0; r < 4; r++) TEST_ASSERT_EQUAL_HEX8(0x20, g[1 + r]);
  TEST_ASSERT_EQUAL_HEX8(0x38, g[5]);
  g += 6;

  // '.' trimmed to its single ink row, centred (pad 3 -> bit 4).
  TEST_ASSERT_EQUAL_UINT8(1, g[0]);
  TEST_ASSERT_EQUAL_HEX8(0x10, g[1]);
}

void test_rotate_full_width_glyph(void) {
  // 8-wide solid bar on row 0: no padding, all 8 bits set in one column.
  const uint8_t src[] = {'F', 2, 0, 'A', 0, 'A', 8,
                         8, 1, 1, 1, 1, 1, 1, 1, 1};
  uint8_t dst[32];
  TEST_ASSERT_EQUAL_UINT32(7 + 2, rotateFontForVertical(src, dst, sizeof(dst)));
  TEST_ASSERT_EQUAL_UINT8(1, dst[7]);
  TEST_ASSERT_EQUAL_HEX8(0xFF, dst[8]);
}

// ---------------------------------------------------------------------------
// DoublePressDetector
// ---------------------------------------------------------------------------
// Holds `pressed` from t0 to t1 (exclusive), sampling every 1 ms; returns
// true if any sample fired.
static bool hold(DoublePressDetector& d, bool pressed, unsigned long t0,
                 unsigned long t1) {
  bool fired = false;
  for (unsigned long t = t0; t != t1; t++) fired |= d.update(pressed, t);
  return fired;
}

void test_dp_fires_on_second_release(void) {
  DoublePressDetector d;
  TEST_ASSERT_FALSE(hold(d, true, 1000, 1100));
  TEST_ASSERT_FALSE(hold(d, false, 1100, 1250));
  TEST_ASSERT_FALSE(hold(d, true, 1250, 1350));
  TEST_ASSERT_TRUE(hold(d, false, 1350, 1450));
}

void test_dp_single_tap_never_fires(void) {
  DoublePressDetector d;
  hold(d, true, 1000, 1100);
  TEST_ASSERT_FALSE(hold(d, false, 1100, 5000));
}

void test_dp_gap_too_long(void) {
  DoublePressDetector d;
  hold(d, true, 1000, 1100);
  hold(d, false, 1100, 1100 + DP_MAX_GAP_MS + 100);
  unsigned long t = 1100 + DP_MAX_GAP_MS + 100;
  hold(d, true, t, t + 100);
  TEST_ASSERT_FALSE(hold(d, false, t + 100, t + 200));
}

void test_dp_tap_then_hold_never_fires(void) {
  // The reset gesture after a stray tap must not toggle.
  DoublePressDetector d;
  hold(d, true, 1000, 1100);
  hold(d, false, 1100, 1200);
  TEST_ASSERT_FALSE(hold(d, true, 1200, 4000));
  TEST_ASSERT_FALSE(hold(d, false, 4000, 4100));
}

void test_dp_long_first_press_never_fires(void) {
  DoublePressDetector d;
  hold(d, true, 1000, 1000 + DP_MAX_PRESS_MS + 100);
  unsigned long t = 1000 + DP_MAX_PRESS_MS + 100;
  hold(d, false, t, t + 100);
  hold(d, true, t + 100, t + 200);
  TEST_ASSERT_FALSE(hold(d, false, t + 200, t + 300));
}

void test_dp_bounce_is_one_press(void) {
  // Contact chatter on a single press must not read as two taps.
  DoublePressDetector d;
  bool fired = false;
  for (unsigned long t = 1000; t < 1010; t++) fired |= d.update(t % 2, t);
  fired |= hold(d, true, 1010, 1100);
  for (unsigned long t = 1100; t < 1110; t++) fired |= d.update(t % 2, t);
  fired |= hold(d, false, 1110, 2000);
  TEST_ASSERT_FALSE(fired);
}

void test_dp_fires_once_then_rearms(void) {
  DoublePressDetector d;
  hold(d, true, 1000, 1100);
  hold(d, false, 1100, 1200);
  hold(d, true, 1200, 1300);
  TEST_ASSERT_TRUE(hold(d, false, 1300, 2000));
  hold(d, true, 2000, 2100);
  hold(d, false, 2100, 2200);
  hold(d, true, 2200, 2300);
  TEST_ASSERT_TRUE(hold(d, false, 2300, 2400));
}

void test_dp_millis_wrap(void) {
  DoublePressDetector d;
  unsigned long t = (unsigned long)-150;  // straddles the 32/64-bit wrap
  hold(d, true, t, t + 80);
  hold(d, false, t + 80, t + 160);
  hold(d, true, t + 160, t + 240);
  TEST_ASSERT_TRUE(hold(d, false, t + 240, t + 320));
}


int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_mode_all);
  RUN_TEST(test_mode_none);
  RUN_TEST(test_mode_single);
  RUN_TEST(test_mode_csv);
  RUN_TEST(test_mode_csv_with_spaces);
  RUN_TEST(test_mode_unknown_token_rejects_whole);
  RUN_TEST(test_mode_empty);
  RUN_TEST(test_loc_valid);
  RUN_TEST(test_loc_label_keeps_spaces);
  RUN_TEST(test_loc_missing_second_comma);
  RUN_TEST(test_loc_no_comma);
  RUN_TEST(test_loc_empty_label);
  RUN_TEST(test_loc_non_numeric);
  RUN_TEST(test_loc_out_of_range);
  RUN_TEST(test_loc_label_truncated);
  RUN_TEST(test_dst_winter_false);
  RUN_TEST(test_dst_summer_true);
  RUN_TEST(test_dst_march_start_boundary);
  RUN_TEST(test_dst_november_end_boundary);
  RUN_TEST(test_next_bit_cycle);
  RUN_TEST(test_format_setup);
  RUN_TEST(test_format_named_masks);
  RUN_TEST(test_format_subset_order);
  RUN_TEST(test_format_parse_roundtrip);
  RUN_TEST(test_market_weekday_open_dst);
  RUN_TEST(test_market_open_close_edges_dst);
  RUN_TEST(test_market_open_edge_standard_time);
  RUN_TEST(test_market_weekend_closed);
  RUN_TEST(test_fetch_in_session);
  RUN_TEST(test_fetch_cold_boot_offhours);
  RUN_TEST(test_fetch_force_when_closed);
  RUN_TEST(test_fetch_close_transition);
  RUN_TEST(test_fetch_skip_when_settled_closed);
  RUN_TEST(test_rotate_rejects_non_v2);
  RUN_TEST(test_rotate_rejects_small_dst);
  RUN_TEST(test_rotate_layout);
  RUN_TEST(test_rotate_full_width_glyph);
  RUN_TEST(test_dp_fires_on_second_release);
  RUN_TEST(test_dp_single_tap_never_fires);
  RUN_TEST(test_dp_gap_too_long);
  RUN_TEST(test_dp_tap_then_hold_never_fires);
  RUN_TEST(test_dp_long_first_press_never_fires);
  RUN_TEST(test_dp_bounce_is_one_press);
  RUN_TEST(test_dp_fires_once_then_rearms);
  RUN_TEST(test_dp_millis_wrap);
  return UNITY_END();
}
