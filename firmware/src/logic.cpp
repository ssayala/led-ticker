#include "logic.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t parseModePayload(const char* in) {
  if (strcmp(in, "all") == 0) return MASK_ALL;
  if (strcmp(in, "none") == 0) return MASK_NONE_REQUEST;

  char buf[64];
  strncpy(buf, in, sizeof(buf) - 1);
  buf[sizeof(buf) - 1] = '\0';

  uint8_t mask = 0;
  char* tok = strtok(buf, ",");
  while (tok) {
    while (*tok == ' ' || *tok == '\t') tok++;
    char* end = tok + strlen(tok);
    while (end > tok && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\n' ||
                         end[-1] == '\r')) {
      *--end = '\0';
    }

    if (strcmp(tok, "stocks") == 0)
      mask |= BIT_STOCKS;
    else if (strcmp(tok, "weather") == 0)
      mask |= BIT_WEATHER;
    else if (strcmp(tok, "clock") == 0)
      mask |= BIT_CLOCK;
    else
      return 0;
    tok = strtok(nullptr, ",");
  }
  return mask;
}

uint8_t nextBit(uint8_t b) {
  if (b == BIT_STOCKS) return BIT_WEATHER;
  if (b == BIT_WEATHER) return BIT_CLOCK;
  return BIT_STOCKS;
}

int formatModeName(char* buf, size_t bufLen, uint8_t enabledMask, bool isSetup) {
  if (isSetup) return snprintf(buf, bufLen, "setup");
  if (enabledMask == 0) return snprintf(buf, bufLen, "none");
  if (enabledMask == MASK_ALL) return snprintf(buf, bufLen, "all");
  int len = 0;
  const char* sep = "";
  if (enabledMask & BIT_STOCKS) {
    len += snprintf(buf + len, bufLen - len, "%sstocks", sep);
    sep = ",";
  }
  if (enabledMask & BIT_WEATHER) {
    len += snprintf(buf + len, bufLen - len, "%sweather", sep);
    sep = ",";
  }
  if (enabledMask & BIT_CLOCK) {
    len += snprintf(buf + len, bufLen - len, "%sclock", sep);
    sep = ",";
  }
  return len;
}

bool parseLocation(const char* entry, ResolvedLocation& out) {
  out.ok = false;
  char buf[MAX_LOCATION_LEN];
  strncpy(buf, entry, sizeof(buf) - 1);
  buf[sizeof(buf) - 1] = '\0';

  char* c1 = strchr(buf, ',');
  if (!c1) return false;
  *c1 = '\0';
  char* c2 = strchr(c1 + 1, ',');
  if (!c2) return false;
  *c2 = '\0';
  const char* label = c2 + 1;
  if (label[0] == '\0') return false;

  char* end;
  float lat = strtof(buf, &end);
  if (end == buf) return false;
  float lon = strtof(c1 + 1, &end);
  if (end == c1 + 1) return false;
  if (lat < -90.0f || lat > 90.0f || lon < -180.0f || lon > 180.0f)
    return false;

  out.lat = lat;
  out.lon = lon;
  strncpy(out.name, label, MAX_LOC_NAME_LEN - 1);
  out.name[MAX_LOC_NAME_LEN - 1] = '\0';
  out.ok = true;
  return true;
}

bool usEasternInDst(const struct tm& u) {
  int m = u.tm_mon + 1;
  if (m < 3 || m > 11) return false;
  if (m > 3 && m < 11) return true;
  int wdayFirst = (u.tm_wday - (u.tm_mday - 1) % 7 + 7) % 7;
  if (m == 3) {
    int secondSunday = 1 + (7 - wdayFirst) % 7 + 7;
    if (u.tm_mday != secondSunday) return u.tm_mday > secondSunday;
    return u.tm_hour >= 7;  // 2:00 EST == 07:00 UTC
  }
  int firstSunday = 1 + (7 - wdayFirst) % 7;
  if (u.tm_mday != firstSunday) return u.tm_mday < firstSunday;
  return u.tm_hour < 6;  // 2:00 EDT == 06:00 UTC
}

bool isMarketOpenAt(time_t now) {
  struct tm utc;
  gmtime_r(&now, &utc);

  time_t etEpoch = now + (usEasternInDst(utc) ? -4 : -5) * 3600;
  struct tm et;
  gmtime_r(&etEpoch, &et);

  if (et.tm_wday == 0 || et.tm_wday == 6) return false;
  int minutes = et.tm_hour * 60 + et.tm_min;
  return minutes >= 9 * 60 + 30 && minutes < 16 * 60;
}

bool shouldFetchStocks(bool force, bool marketOpen, bool haveData,
                       bool marketWasOpen) {
  if (force) return true;         // config change / explicit refresh
  if (!haveData) return true;     // cold boot: fetch even off-hours
  if (marketOpen) return true;    // normal in-session refresh
  return marketWasOpen;           // just closed: grab the settled close once
}

size_t rotateFontForVertical(const uint8_t* src, uint8_t* dst, size_t dstCap) {
  const size_t kHeader = 7;
  if (src[0] != 'F' || src[1] != 2 || dstCap < kHeader) return 0;
  const unsigned first = (src[2] << 8) | src[3];
  const unsigned last = (src[4] << 8) | src[5];
  if (last < first) return 0;
  memcpy(dst, src, kHeader);

  size_t in = kHeader, out = kHeader;
  for (unsigned code = first; code <= last; code++) {
    const uint8_t w = src[in++];
    const uint8_t* cols = src + in;
    in += w;

    uint8_t inkRows = 0;
    for (uint8_t c = 0; c < w; c++) inkRows |= cols[c];

    if (w == 0 || inkRows == 0) {
      const uint8_t blank = w ? VERTICAL_BLANK_ROWS : 0;
      if (out + 1 + blank > dstCap) return 0;
      dst[out++] = blank;
      memset(dst + out, 0, blank);
      out += blank;
      continue;
    }

    uint8_t top = 0, bottom = 7;
    while (!(inkRows & (1 << top))) top++;
    while (!(inkRows & (1 << bottom))) bottom--;
    const uint8_t outW = bottom - top + 1;
    if (out + 1 + outW > dstCap) return 0;

    // Viewer (x right, y down) after a CW turn: y = old column index,
    // x = 7 - old row. Centre the glyph across the 8-px panel width.
    const uint8_t span = w > 8 ? 8 : w;
    const uint8_t pad = (8 - span) / 2;
    dst[out++] = outW;
    for (uint8_t r = top; r <= bottom; r++) {
      uint8_t col = 0;
      for (uint8_t c = 0; c < span; c++)
        if (cols[c] & (1 << r)) col |= 1 << (7 - (c + pad));
      dst[out++] = col;
    }
  }
  return out;
}

bool DoublePressDetector::update(bool pressedRaw, unsigned long nowMs) {
  if (pressedRaw != raw_) {
    raw_ = pressedRaw;
    rawChangeMs_ = nowMs;
  }

  if (state_ == WAIT_SECOND && nowMs - edgeMs_ > DP_MAX_GAP_MS) state_ = IDLE;
  if ((state_ == FIRST_DOWN || state_ == SECOND_DOWN) &&
      nowMs - edgeMs_ > DP_MAX_PRESS_MS)
    state_ = IDLE;  // a hold, not a tap; its release is ignored in IDLE

  if (raw_ == stable_ || nowMs - rawChangeMs_ < DP_DEBOUNCE_MS) return false;
  stable_ = raw_;

  switch (state_) {
    case IDLE:
      if (stable_) {
        state_ = FIRST_DOWN;
        edgeMs_ = nowMs;
      }
      break;
    case FIRST_DOWN:
      if (!stable_) {
        state_ = WAIT_SECOND;
        edgeMs_ = nowMs;
      }
      break;
    case WAIT_SECOND:
      if (stable_) {
        state_ = SECOND_DOWN;
        edgeMs_ = nowMs;
      }
      break;
    case SECOND_DOWN:
      if (!stable_) {
        state_ = IDLE;
        return true;
      }
      break;
  }
  return false;
}
