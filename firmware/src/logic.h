#pragma once

#include <stddef.h>
#include <stdint.h>
#include <time.h>

// Pure logic extracted from main.cpp: no Arduino / display / NVS deps and no
// globals, so it is unit-tested on the host (test/test_logic). Keep it that
// way — anything touching hardware or shared state belongs in main.cpp.

// ---------------------------------------------------------------------------
// Display category bitmask
// ---------------------------------------------------------------------------
// 0x02 is reserved (the tombstoned BIT_MESSAGES); legacy NVS masks are stripped
// via `& MASK_ALL` on load in main.cpp.
#define BIT_STOCKS 0x01
#define BIT_WEATHER 0x04
#define BIT_CLOCK 0x08
#define MASK_ALL (BIT_STOCKS | BIT_WEATHER | BIT_CLOCK)

// Parser sentinel for the explicit "none" mode (sign-only with idle pixel
// between signs). Distinct from 0 (which parseModePayload returns for invalid
// input) so applyPendingMode can tell them apart. Never stored in enabledMask —
// that holds 0 when "none" is the active selection.
#define MASK_NONE_REQUEST 0x80

// Parse a Mode-characteristic payload into an enabled-category mask:
//   "all"  -> MASK_ALL
//   "none" -> MASK_NONE_REQUEST
//   CSV of stocks|weather|clock (surrounding whitespace tolerated) -> OR of bits
//   anything malformed (unknown token, empty) -> 0
uint8_t parseModePayload(const char* in);

// Cyclic rotation order of the category bits: STOCKS -> WEATHER -> CLOCK ->
// STOCKS. Any non-category input falls through to BIT_STOCKS.
uint8_t nextBit(uint8_t b);

// Inverse of parseModePayload: render an enabled-category mask back to its
// canonical string. `isSetup` short-circuits to "setup" (the display is in
// MODE_SETUP, mask irrelevant). Returns the written length (snprintf
// semantics). Round-trips: parseModePayload(formatModeName(mask)) == mask.
int formatModeName(char* buf, size_t bufLen, uint8_t enabledMask, bool isSetup);

// ---------------------------------------------------------------------------
// Weather locations
// ---------------------------------------------------------------------------
#define MAX_LOCATION_LEN 48  // "lat,lon,label" entry from the client
#define MAX_LOC_NAME_LEN 24  // display label shown on the matrix

struct ResolvedLocation {
  bool ok;
  float lat;
  float lon;
  char name[MAX_LOC_NAME_LEN];
};

// Parse a "lat,lon,label" entry into coordinates + display label. The client
// (companion app / CLI) does the geocoding; the device never resolves place names. No
// network. Returns false on a malformed entry or out-of-range coordinates,
// leaving out.ok false so the fetch skips it.
bool parseLocation(const char* entry, ResolvedLocation& out);

// ---------------------------------------------------------------------------
// US Eastern DST
// ---------------------------------------------------------------------------
// True if US Eastern Time observes DST at the given UTC time (second Sunday of
// March 02:00 EST -> first Sunday of November 02:00 EDT). `u` must be a UTC tm;
// the transition is resolved to the hour.
bool usEasternInDst(const struct tm& u);

// ---------------------------------------------------------------------------
// US equity market hours
// ---------------------------------------------------------------------------
// True if the US stock market is open at UTC instant `now`: a weekday between
// 09:30 and 16:00 US Eastern (DST-aware via usEasternInDst). Regular session
// only — does not model exchange holidays. `now` is a UTC epoch.
bool isMarketOpenAt(time_t now);

// Whether the stock fetcher should hit the API on this tick. Fetches during
// market hours, on `force` (config change), and on cold boot (`haveData` false).
// Also fires exactly once on the open->closed transition (`marketWasOpen` true
// while `marketOpen` is now false) so the price held overnight is the settled
// close, not a quote from up to a fetch interval before 16:00. The caller must
// remember `marketOpen` as the next call's `marketWasOpen`, updating it only on
// a successful fetch so a failed close fetch retries.
bool shouldFetchStocks(bool force, bool marketOpen, bool haveData,
                       bool marketWasOpen);

// ---------------------------------------------------------------------------
// Vertical orientation
// ---------------------------------------------------------------------------
// Panel turned 90° clockwise: the module chain runs top-to-bottom and the
// horizontal left-scroll reads as bottom-to-top. Each glyph is redrawn upright
// in that frame and trimmed to its ink rows, so a glyph's width becomes its
// height (stacked letters stay compact).

// Worst-case output size: v2 header + 256 glyphs of [width][8 cols].
#define VERTICAL_FONT_CAP (7 + 256 * 9)

// Rotate an MD_MAX72XX v2 font table (header 'F', 2, ...) for the vertical
// panel. Returns bytes written, or 0 if the source isn't v2 or dst is too
// small. Ink-less glyphs (space) become VERTICAL_BLANK_ROWS blank columns;
// zero-width glyphs stay zero-width.
#define VERTICAL_BLANK_ROWS 2
size_t rotateFontForVertical(const uint8_t* src, uint8_t* dst, size_t dstCap);

// ---------------------------------------------------------------------------
// Button double-press
// ---------------------------------------------------------------------------
#define DP_DEBOUNCE_MS 30
#define DP_MAX_PRESS_MS 500  // longer presses aren't taps (keeps clear of the reset hold)
#define DP_MAX_GAP_MS 400    // release-to-second-press window

// Feed raw button samples each loop; update() returns true once per completed
// tap-tap. Fires on the second release, so a tap followed by a long hold
// (the factory-reset gesture) never toggles.
class DoublePressDetector {
 public:
  bool update(bool pressedRaw, unsigned long nowMs);

 private:
  enum State { IDLE, FIRST_DOWN, WAIT_SECOND, SECOND_DOWN };
  State state_ = IDLE;
  bool raw_ = false;
  bool stable_ = false;
  unsigned long rawChangeMs_ = 0;
  unsigned long edgeMs_ = 0;
};
