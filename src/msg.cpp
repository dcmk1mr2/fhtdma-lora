#include "msg.h"
#include "app.h"
#include "config.h"
#include "net.h"
#include "packet.h"
#include "radio.h"
#include "settings.h"
#include "terminal.h"

namespace msg {

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

// ---- Sender side ----------------------------------------------------------

struct Pending {
  bool used;
  bool directed;
  uint16_t seq;
  uint8_t tries;       // transmissions queued so far
  uint32_t sentMs;     // when the latest copy went on the air (0 = still queued)
  uint32_t queuedMs;   // when the latest copy was queued
  uint8_t heard[32];   // bitmap of addresses that acknowledged
  uint8_t heardCount;
  char to[9];          // directed: the call sign after '@'
  char text[PKT_TEXT_MAX + 1];
};
static Pending s_pend[MAX_PENDING];

static bool queueText(Pending& m) {
  uint8_t buf[PKT_MAX_LEN];
  PktHeader h = {PKT_TEXT, netTag(), net::myAddr(), 0, m.seq};
  size_t len = pktEncode(h, (const uint8_t*)m.text, strlen(m.text), buf, sizeof(buf));
  if (!len) return false;
  portENTER_CRITICAL(&s_mux);
  uint32_t prevSent = m.sentMs;
  m.sentMs = 0;  // set again by onTxStart when this copy goes on the air
  portEXIT_CRITICAL(&s_mux);
  if (!radio::send(buf, len)) {
    portENTER_CRITICAL(&s_mux);
    m.sentMs = prevSent;  // radio queue full: the caller tries again later
    portEXIT_CRITICAL(&s_mux);
    return false;
  }
  m.queuedMs = millis();
  m.tries++;
  return true;
}

// "@CALL rest": copies CALL (up to 8 chars) into to. Returns false if the
// text is not directed.
static bool parseTo(const char* text, char* to, size_t toMax) {
  if (text[0] != '@') return false;
  size_t i = 1;
  while (text[i] && text[i] != ' ' && text[i] != ',' && text[i] != ':' && i - 1 < toMax - 1) {
    to[i - 1] = text[i];
    i++;
  }
  to[i - 1] = 0;
  return i > 1;
}

bool send(const char* text, const char*& why) {
  why = "";
  int slot = -1;
  for (int i = 0; i < MAX_PENDING; i++)
    if (!s_pend[i].used) {
      slot = i;
      break;
    }
  if (slot < 0) {
    why = "still waiting for acknowledgements, try again in a moment";
    return false;
  }
  Pending& m = s_pend[slot];
  memset(&m, 0, sizeof(m));
  strlcpy(m.text, text, sizeof(m.text));
  m.directed = parseTo(m.text, m.to, sizeof(m.to));
  m.seq = app::nextSeq();
  if (!queueText(m)) {
    why = "send queue full, try again";
    return false;
  }
  m.used = true;
  return true;
}

void onTxStart(uint8_t type, uint16_t seq) {
  if (type != PKT_TEXT) return;
  uint32_t now = millis();
  portENTER_CRITICAL(&s_mux);
  for (int i = 0; i < MAX_PENDING; i++)
    if (s_pend[i].used && s_pend[i].seq == seq && s_pend[i].sentMs == 0) s_pend[i].sentMs = now ? now : 1;
  portEXIT_CRITICAL(&s_mux);
}

// How long to wait for ACKs after the text went on the air: every node gets
// its own slot within one frame; allow two frames plus some slack.
static uint32_t ackWaitMs() {
  if (!radio::hopping()) return 2000;
  return (2u * net::currentN() + 4u) * (SLOT_US / 1000);
}

static void finish(Pending& m) {
  char line[160];
  int l;
  if (m.directed) {
    if (m.heardCount)
      l = snprintf(line, sizeof(line), "[delivered to %s", m.to);
    else
      l = snprintf(line, sizeof(line), "[not acknowledged by %s", m.to);
  } else if (m.heardCount) {
    l = snprintf(line, sizeof(line), "[heard by %u:", m.heardCount);
    int shown = 0;
    for (int a = 0; a < 256 && l < (int)sizeof(line) - 16; a++)
      if (m.heard[a >> 3] & (1 << (a & 7))) {
        l += snprintf(line + l, sizeof(line) - l, "%s %s", shown ? "," : "", net::nodeLabel((uint8_t)a));
        shown++;
      }
    if (shown < m.heardCount) l += snprintf(line + l, sizeof(line) - l, " ...");
  } else {
    l = snprintf(line, sizeof(line), "[not acknowledged");
  }
  if (l < (int)sizeof(line) - 30)
    snprintf(line + l, sizeof(line) - l, m.tries > 1 ? " after %u tries]" : "]", m.tries);
  char shortText[16];
  strlcpy(shortText, m.text, sizeof(shortText));
  terminal::printAsync("%s \"%s%s\"", line, shortText, strlen(m.text) >= sizeof(shortText) ? "..." : "");
  m.used = false;
}

void onAck(uint8_t src, const uint8_t* p, size_t plen) {
  uint8_t me = net::myAddr();
  if (me == ADDR_NONE || src == ADDR_NONE) return;
  for (size_t o = 0; o + 3 <= plen; o += 3) {
    if (p[o] != me) continue;
    uint16_t seq = (uint16_t)(p[o + 1] | (p[o + 2] << 8));
    for (int i = 0; i < MAX_PENDING; i++) {
      Pending& m = s_pend[i];
      if (!m.used || m.seq != seq) continue;
      if (!(m.heard[src >> 3] & (1 << (src & 7)))) {
        m.heard[src >> 3] |= (uint8_t)(1 << (src & 7));
        m.heardCount++;
      }
      // Directed: only the addressee acknowledges, so one ACK is delivery.
      if (m.directed) finish(m);
    }
  }
}

// ---- Receiver side --------------------------------------------------------

struct Seen {
  uint8_t src;
  uint16_t seq;
  uint32_t ms;
};
static const int SEEN_MAX = 32;
static const uint32_t SEEN_KEEP_MS = 120000;
static Seen s_seen[SEEN_MAX];
static int s_seenNext = 0;

static uint8_t s_ack[ACK_MAX_ENTRIES * 3];
static int s_ackCount = 0;
static uint32_t s_ackFirstMs = 0;
static uint32_t s_ackJitterMs = 0;

static void queueAck(uint8_t src, uint16_t seq) {
  portENTER_CRITICAL(&s_mux);
  bool have = false;
  for (int i = 0; i < s_ackCount; i++)
    if (s_ack[i * 3] == src && s_ack[i * 3 + 1] == (uint8_t)seq && s_ack[i * 3 + 2] == (uint8_t)(seq >> 8)) have = true;
  if (!have) {
    if (s_ackCount == ACK_MAX_ENTRIES) {  // drop the oldest
      memmove(s_ack, s_ack + 3, (ACK_MAX_ENTRIES - 1) * 3);
      s_ackCount--;
    }
    if (s_ackCount == 0) {
      s_ackFirstMs = millis();
      s_ackJitterMs = 30 + (uint32_t)random(0, 400);
    }
    s_ack[s_ackCount * 3] = src;
    s_ack[s_ackCount * 3 + 1] = (uint8_t)seq;
    s_ack[s_ackCount * 3 + 2] = (uint8_t)(seq >> 8);
    s_ackCount++;
  }
  portEXIT_CRITICAL(&s_mux);
}

static bool callIsMe(const char* to) { return strcasecmp(to, g_settings.name) == 0; }

bool onText(uint8_t src, uint16_t seq, const char* text) {
  char to[9];
  bool directed = parseTo(text, to, sizeof(to));
  if (!directed || callIsMe(to)) queueAck(src, seq);
  uint32_t now = millis();
  for (int i = 0; i < SEEN_MAX; i++) {
    Seen& s = s_seen[i];
    if (s.ms && s.src == src && s.seq == seq && now - s.ms < SEEN_KEEP_MS) {
      s.ms = now ? now : 1;
      return false;  // a retry of a text already shown
    }
  }
  s_seen[s_seenNext] = {src, seq, now ? now : 1};
  s_seenNext = (s_seenNext + 1) % SEEN_MAX;
  return true;
}

size_t takeAck(uint8_t* buf, size_t max) {
  portENTER_CRITICAL(&s_mux);
  size_t n = (size_t)s_ackCount * 3;
  if (n > max) n = max - max % 3;
  if (n) {
    memcpy(buf, s_ack, n);
    int left = s_ackCount - (int)(n / 3);
    memmove(s_ack, s_ack + n, (size_t)left * 3);
    s_ackCount = left;
  }
  portEXIT_CRITICAL(&s_mux);
  return n;
}

void loop() {
  uint32_t now = millis();
  // Unslotted (hop off on a ham band): no own slot, send ACKs after a short
  // random delay so several receivers don't all answer at once.
  if (!radio::hopping() && s_ackCount && now - s_ackFirstMs >= s_ackJitterMs) {
    uint8_t pl[ACK_MAX_ENTRIES * 3];
    size_t n = takeAck(pl, sizeof(pl));
    if (n) {
      uint8_t buf[PKT_MAX_LEN];
      PktHeader h = {PKT_ACK, netTag(), net::myAddr(), 0, 0};
      size_t len = pktEncode(h, pl, n, buf, sizeof(buf));
      if (len) radio::send(buf, len);
    }
  }
  for (int i = 0; i < MAX_PENDING; i++) {
    Pending& m = s_pend[i];
    if (!m.used) continue;
    portENTER_CRITICAL(&s_mux);
    uint32_t sent = m.sentMs;
    portEXIT_CRITICAL(&s_mux);
    if (sent == 0) {
      // Never went out (radio blocked, net lost): give up after a while.
      if (now - m.queuedMs > 60000) {
        terminal::printAsync("[not sent: radio did not transmit it] \"%s\"", m.text);
        m.used = false;
      }
      continue;
    }
    if (now - sent < ackWaitMs()) continue;
    if (m.heardCount == 0 && m.tries <= g_settings.textRetries) {
      queueText(m);  // if the radio queue is full, it is tried again next loop
      continue;
    }
    finish(m);
  }
}

int pendingCount() {
  int n = 0;
  for (int i = 0; i < MAX_PENDING; i++) n += s_pend[i].used;
  return n;
}

void printStatus(Print& out) {
  out.printf("Text:      %d waiting for ACK, retries %u, %d ACKs to send\r\n", pendingCount(), g_settings.textRetries,
             s_ackCount);
}

}  // namespace msg
