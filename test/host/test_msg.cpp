// Host test for text ACK/retry (msg.cpp). Build and run from this folder:
//   g++ -std=gnu++17 -I sim -I ../../include -I ../../src test_msg.cpp ../../src/msg.cpp ../../src/packet.cpp -o msgt && ./msgt
#include "Arduino.h"
#include "../../src/settings.h"
#include "../../src/msg.h"
#include "../../src/net.h"
#include "../../src/radio.h"
#include "../../src/app.h"
#include "../../src/terminal.h"
#include "../../src/packet.h"
#include <string>
#include <vector>

Settings g_settings;
EspClass ESP;
static uint32_t g_ms = 1000;
uint32_t millis() { return g_ms; }
long random(long a, long b) { return a + rand() % (b - a); }
uint8_t netTag() { return 0x42; }
static uint16_t g_seq = 100;
namespace app { uint16_t nextSeq() { return g_seq++; } }
namespace net {
uint8_t myAddr() { return 3; }
uint16_t currentN() { return 8; }
const char* nodeLabel(uint8_t a) { static char b[4][12]; static int k; char* s = b[k++ & 3]; snprintf(s, 12, "N%u", a); return s; }
}
static std::vector<std::vector<uint8_t>> g_sent;
static bool g_queueFull = false;
namespace radio {
bool send(const uint8_t* d, size_t l, int) { if (g_queueFull) return false; g_sent.emplace_back(d, d + l); return true; }
bool hopping() { return true; }
}
static std::vector<std::string> g_out;
namespace terminal {
void printAsync(const char* f, ...) { char b[300]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); g_out.push_back(b); printf("  > %s\n", b); }
}
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// Radio "transmits" the last queued packet: calls the TX hook.
static uint16_t airLast() {
  auto& p = g_sent.back();
  uint16_t seq = p[4] | (p[5] << 8);
  msg::onTxStart(p[0] & 0x3F, seq);
  return seq;
}
static void run(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 10) { g_ms += 10; msg::loop(); } }
static void ack(uint8_t from, uint8_t orig, uint16_t seq) { uint8_t p[3] = {orig, (uint8_t)seq, (uint8_t)(seq >> 8)}; msg::onAck(from, p, 3); }
static bool outHas(const char* s) { for (auto& o : g_out) if (o.find(s) != std::string::npos) return true; return false; }

int main() {
  g_settings.textRetries = 2;
  strcpy(g_settings.name, "W6MRR");
  const char* why;
  uint32_t wait = (2 * 8 + 4) * 140;

  printf("1. broadcast heard by two nodes, no retry\n");
  CHECK(msg::send("hello all", why), "send");
  CHECK(g_sent.size() == 1, "queued once");
  uint16_t s1 = airLast();
  ack(5, 3, s1); ack(7, 3, s1); ack(7, 3, s1); ack(9, 4, s1);  // dup, and one for another node
  run(wait + 50);
  CHECK(g_sent.size() == 1, "no retry, sent %zu", g_sent.size());
  CHECK(outHas("[heard by 2: N5, N7]"), "result line");
  CHECK(msg::pendingCount() == 0, "freed");

  printf("2. broadcast nobody hears: 1 + 2 retries, same seq\n");
  g_out.clear(); g_sent.clear();
  msg::send("anyone?", why);
  uint16_t s2 = airLast();
  run(wait + 50); CHECK(g_sent.size() == 2, "retry 1"); CHECK(airLast() == s2, "same seq");
  run(wait + 50); CHECK(g_sent.size() == 3, "retry 2"); airLast();
  run(wait + 50); CHECK(g_sent.size() == 3, "no 3rd retry");
  CHECK(outHas("[not acknowledged after 3 tries]"), "fail line");

  printf("3. timer only starts when the text goes on air\n");
  g_out.clear(); g_sent.clear();
  msg::send("slow", why);
  run(5000);  // still queued (busy slots)
  CHECK(g_sent.size() == 1, "no retry before TX");
  uint16_t s3 = airLast();
  run(500); ack(6, 3, s3);
  run(wait);
  CHECK(outHas("[heard by 1: N6]"), "heard after late TX");

  printf("4. directed: delivered on the addressee's ACK\n");
  g_out.clear(); g_sent.clear();
  msg::send("@KD2ABC meet at 5", why);
  uint16_t s4 = airLast();
  run(wait + 50); CHECK(g_sent.size() == 2, "retried"); airLast();
  run(300); ack(12, 3, s4); run(10);
  CHECK(outHas("[delivered to KD2ABC after 2 tries]"), "delivered");
  CHECK(msg::pendingCount() == 0, "freed");

  printf("5. receiver: dedupe, ack each copy, directed filter\n");
  g_out.clear(); g_sent.clear();
  CHECK(msg::onText(5, 900, "hi") == true, "new shown");
  CHECK(msg::onText(5, 900, "hi") == false, "dup hidden");
  CHECK(msg::onText(6, 900, "hi") == true, "other src shown");
  CHECK(msg::onText(5, 901, "@kd2abc x") == true, "directed to other shown");
  CHECK(msg::onText(5, 902, "@w6mrr x") == true, "directed to me shown");
  uint8_t buf[64];
  size_t n = msg::takeAck(buf, sizeof buf);
  CHECK(n == 9, "3 entries (dup merged, other-directed not acked), got %zu", n);
  CHECK(buf[0] == 5 && (buf[1] | buf[2] << 8) == 900, "entry 0");
  CHECK(buf[3] == 6, "entry 1");
  CHECK(buf[6] == 5 && (buf[7] | buf[8] << 8) == 902, "entry 2");
  CHECK(msg::takeAck(buf, sizeof buf) == 0, "drained");
  CHECK(msg::onText(5, 900, "hi") == false, "retry still hidden");
  CHECK(msg::takeAck(buf, sizeof buf) == 3, "but acked again");

  printf("6. ACK overflow keeps newest 13, takeAck honours max\n");
  for (int i = 0; i < 20; i++) msg::onText(8, 2000 + i, "x");
  n = msg::takeAck(buf, 30);
  CHECK(n == 30, "10 entries fit in 30 bytes, got %zu", n);
  CHECK((buf[1] | buf[2] << 8) == 2007, "oldest kept = 2007");
  CHECK(msg::takeAck(buf, sizeof buf) == 9, "3 left");

  printf("7. pending limit and full radio queue\n");
  g_sent.clear();
  for (int i = 0; i < 4; i++) CHECK(msg::send("q", why), "send %d", i);
  CHECK(!msg::send("q", why), "5th refused");
  run(61000);
  CHECK(outHas("[not sent: radio did not transmit it]"), "gave up on untransmitted");
  CHECK(msg::pendingCount() == 0, "freed");
  g_queueFull = true;
  CHECK(!msg::send("q", why), "queue full refused");
  CHECK(msg::pendingCount() == 0, "not tracked");
  g_queueFull = false;
  msg::send("q", why); airLast(); g_queueFull = true;
  run(wait + 200); CHECK(msg::pendingCount() == 1, "waiting to requeue");
  g_queueFull = false; run(20);
  CHECK(g_sent.size() == 6, "requeued once queue frees, sent %zu", g_sent.size());

  printf(fails ? "%d FAILED\n" : "all msg tests passed\n", fails);
  return fails ? 1 : 0;
}
