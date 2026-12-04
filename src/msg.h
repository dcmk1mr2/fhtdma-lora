#pragma once
#include <Arduino.h>

// Text messages with acknowledgement and retry (PKT_TEXT + PKT_ACK).
//
// Sending: a text goes out in our next own slot. Nodes that hear it answer
// with an ACK in their own slot. A text starting with "@CALL " is directed:
// only the node whose call sign is CALL acknowledges it (everyone still sees
// it). Without an acknowledgement the text is sent again with the same
// sequence number, up to `set retries` more times (broadcast: only when no
// node at all acknowledged it). The terminal then shows who heard it.
//
// Receiving: a repeated text (same source and sequence number) is shown once
// but acknowledged every time, since our first ACK may have been lost.
//
// ACK payload: 1-13 entries of 3 bytes: original source address (uint8),
// original sequence number (uint16 LE). Several texts are acknowledged in one
// packet. Nodes older than 0.15 ignore ACKs.
namespace msg {

static const int ACK_MAX_ENTRIES = 13;
static const int MAX_PENDING = 4;  // texts waiting for acknowledgement

// Main task. Queues the text (cut to PKT_TEXT_MAX) and tracks it.
// Returns false if the radio queue is full or MAX_PENDING texts are waiting.
bool send(const char* text, const char*& why);

// Main task (radio::loop delivers packets there).
// A received TEXT: returns true when it is new and should be shown.
bool onText(uint8_t src, uint16_t seq, const char* text);
void onAck(uint8_t src, const uint8_t* p, size_t plen);

// Radio task, from the slot filler: an ACK payload when one is waiting.
size_t takeAck(uint8_t* buf, size_t max);

// Radio task: a packet of this type and sequence number just went on the air.
void onTxStart(uint8_t type, uint16_t seq);

void loop();  // main loop: retries, results, unslotted ACKs

int pendingCount();
void printStatus(Print& out);

}  // namespace msg
