# SmartPixel remote protocol (SPX1)

How the SmartPixel Controller app talks to a board (ESP8266 or ESP32) running `examples/RemoteControl`. Everything after the handshake is
encrypted and authenticated, so only a phone that has paired with the board can read or change anything.

## Transports

| Port | Use |
| ---- | --- |
| UDP 4210 | Discovery, handshake and all data. Best for live pixel streaming. |
| TCP 4211 | The same packets, each prefixed with its length as a big-endian `u16`. Reliable, and the board pushes state changes to it. |

The board also announces itself over mDNS as `_smartpixel._udp`.

## Pairing with a PIN

The board makes a random 128-bit key `K` on first start and keeps it in flash. `K` never leaves the board in the clear and
nobody types it. A phone gets `K` through a pairing exchange that is protected by a six digit PIN:

* While nothing is paired the board shows a random six digit PIN on the serial monitor (every few seconds, with its address)
  and, on a panel at least 7 rows tall, as scrolling text. A strip or a small panel therefore pairs through the monitor.
* A paired phone can open pairing again (`OPEN_PAIRING`, or `pair` on the serial monitor). The board then shows a new PIN for
  2 minutes, so more phones can be added.
* A new key is made by holding the FLASH button for 5 seconds, by typing `newcode` on the serial monitor, or from the app
  (`SET_KEY`). A factory reset from the app clears everything. All of them leave the board unpaired with a new PIN, except
  `SET_KEY`, which keeps the phone that sent it paired and drops the others.

The exchange, over UDP or TCP, with `A` the phone and `B` the board:

```
A -> B  53 07 | A_pub (32)                         PAIR_INIT: A_pub is an ephemeral X25519 public key
B -> A  53 08 | B_pub (32)                         PAIR_REPLY: B_pub is an ephemeral X25519 public key

shared = X25519(a_priv, B_pub) = X25519(b_priv, A_pub)
P = HMAC-SHA256(shared, "SPX1pair" | A_pub | B_pub)

A -> B  53 09 | HMAC-SHA256(P, "SPX1app" | PIN)[0..16]        PAIR_PROOF: PIN is the six ASCII digits
B -> A  53 0A | 00 | K xor HMAC-SHA256(P, "SPX1mask" | PIN)[0..16]
               | HMAC-SHA256(P, "SPX1dev" | PIN | the 16 masked bytes)[0..16]      PAIR_DONE
B -> A  53 0A | 01 | tries left                     wrong PIN
B -> A  53 0A | 02 | 00                             wrong PIN for the last time, B made a new PIN
B -> A  53 0A | 03                                  pairing is not open, or no PAIR_INIT came before
```

A checks the last tag before it trusts `K`, so it knows the board knew the PIN too. After pairing, the PIN is forgotten and
the normal handshake below runs with `K`.

Why a short PIN is enough here: the X25519 exchange hides the proof from anyone who only listens, so the PIN cannot be
tried offline against a recording. Guessing online is limited by the board: three wrong PINs and it makes a new one, a
`PAIR_INIT` is answered at most every 400 ms, and the PIN works for one pairing only. The PIN is checked for the exchange of
the address it came from. The remaining weak spot is someone on the same Wi-Fi who actively sits between the phone and the
board *during* pairing: they can record the phone's proof and try the million PINs offline, then pair themselves. Pair on a
network you trust, and check the app shows the board you expect. A password-authenticated key exchange (SPAKE2) would close
this and is not implemented.

## Packets

```
header (14 bytes)   magic 0x53 | type | session id (4) | counter (8)
body                ciphertext (n bytes) | GCM tag (16 bytes)
```

All numbers are big-endian. Packet types:

| Type | Name | Direction | Encrypted |
| ---- | ---- | --------- | --------- |
| 1 | HELLO | app to board | no |
| 2 | CHALLENGE | board to app | no |
| 3 | DATA to device | app to board | yes |
| 4 | DATA to client | board to app | yes |
| 5 | DISCOVER | app to board (broadcast) | no |
| 6 | ANNOUNCE | board to app | no |

### Handshake

1. App sends `HELLO`: `53 01 | clientNonce (8 random bytes)`.
2. Board answers `CHALLENGE`: `53 02 | serverNonce (8) | session id (4)`.
3. Both sides derive two 128-bit keys from the key `K`:

```
key_app_to_board = HMAC-SHA256(K, "SPX1c2s" | clientNonce | serverNonce | sid)[0..16]
key_board_to_app = HMAC-SHA256(K, "SPX1s2c" | clientNonce | serverNonce | sid)[0..16]
```

4. The app sends data. A board that cannot open the packet ignores it, so a phone with the wrong key simply gets no answer.

### Data packets

AES-128-GCM. The nonce is the 12 bytes `session id | counter` of the header, the associated data is the whole 14 byte
header. Each side counts its own packets from 1 and never reuses a counter. The board accepts a packet once, within a
window of 64 counters behind the newest, which allows UDP reordering but stops replays. Counter 0 is invalid.

Sessions that stay silent for 20 seconds are dropped (the app sends a `PING` every few seconds). A half open session
lives 10 seconds, handshakes are limited to one per 20 ms, and a flood can only push out half open
sessions, never an established one. At most 4 sessions exist at a time.

### Discovery

`DISCOVER` is `53 05 | nonce (8)`. The board answers `ANNOUNCE` straight away, without any key:

```
53 06 | nonce echo (8) | id (6) | version | width u16 | height u16 | flags | name length | name
flags: bit0 not paired yet, bit1 RGBW LEDs, bit2 access point mode, bit3 pairing is open (a PIN is showing)
```

It tells the app the name and size only, nothing else.

## Messages

The first byte is the message type. Messages from the app are below `0x80`, answers are `0x80` and above. Every message
that changes something is answered with the new `STATE`; a message that is refused is answered with
`ACK: 8F | message type | status` (0 ok, 1 bad arguments, 2 unsupported, 3 too big).

| Code | Name | Body |
| ---- | ---- | ---- |
| 01 | PING | 4 bytes token, answered with PONG that echoes it and adds uptime, signal and heap |
| 02 | GET_INFO | answered with INFO (version, size, wiring, name, effect count, enabled bitmap...) |
| 03 | GET_STATE | answered with STATE |
| 04 | GET_EFFECTS | list of `id, name` in chunks that fit one datagram |
| 05 | GET_PALETTES | `count`, then `id, name` for each palette |
| 06 | GET_PLAYLIST | the stored playlist |
| 07 | GET_USER_PALETTES | the palettes the user made: `count`, then `slot, colors, (position, RGB) * colors, name length, name` for each. Their palette id is 200 + slot |
| 10 | SET | `param, value` (see below) |
| 11 | SET_COLORS | `count (0..3), RGB * count` |
| 12 | SET_BACKGROUND | `RGB` |
| 13 | SET_TEXT | `flags (bit0 loop), size (1..4), speed, RGB text, RGB background, length, text` |
| 14 | SET_PLAYLIST | `count (0..8)`, then per item `effect, seconds u16, speed, intensity, palette` |
| 15 | SAVE | write settings to flash now (otherwise they are saved 3 seconds after the last change) |
| 16 | SET_NAME | `length, name` |
| 17 | SET_WIFI | `ssid length, ssid, password length, password`, the board restarts and joins it |
| 18 | REBOOT | |
| 19 | SET_KEY | 16 bytes, the new key. Other phones have to pair again |
| 1A | FACTORY_RESET | clears settings, key and Wi-Fi |
| 1B | SET_GRID | `columns u16, rows u16, layout flags`. Up to 65535 LEDs and 32767 per side. Status 3 if the board does not have the memory, it then keeps its old grid. A fresh board reports 1 x 1, which tells the app to ask for the size |
| 1C | SET_LEDS | `pin, color order (0..5: GRB RGB BRG RBG GBR BGR), white (0/1)`. A fresh board starts with RGB |
| 1D | OPEN_PAIRING | shows a new PIN for 2 minutes so another phone can pair |
| 1E | SET_PALETTE | `slot, colors (2..8), (position, RGB) * colors, name length, name`, positions rising. 0 colors removes it. INFO has the number of slots and of colors per palette |
| 1F | SET_TEXT_IMAGE | the same as SET_TEXT, then `scale (1..16), height (1..64), width u16, bits`: the text drawn by the app in a font of its own, one bit per pixel. Column after column from the left, `(height + 7) / 8` bytes each, lowest bit on top. The picture is not saved: after a restart the board shows the text in its built-in font. INFO ends with the most bytes it takes (u16, 1280) |
| 20 | PIXELS | `flags, start u16, count u16, data`. Flags: bit0 show now, bit1 RGB565 instead of RGB888. Index is `y * width + x`. Not answered. |
| 21 | FILL | `flags, RGB`, fills the whole grid |
| 22 | STREAM_END | back to the animation |

`SET` parameters: power, brightness, mode, effect, speed, intensity, palette, reverse, fps, easing, gamma, rotation,
mirror, shuffle, transition time, stream timeout, next, previous and random. Values are checked, a bad one is refused and
changes nothing.

### Streaming

`PIXELS` and `FILL` switch the board to stream mode, where the animation and the playlist stop and the app draws. If
nothing arrives for the stream timeout (2 seconds by default) the board goes back to what it was doing and tells the app.
A packet holds up to about 450 RGB888 pixels (900 in RGB565), so a 16x16 grid is one packet and a 32x32 grid is three.

## What this protects against, and what it does not

* Reading or changing the board from the network without having paired: not possible, every message is AES-GCM encrypted.
* Replaying or editing recorded packets: rejected by the counter window and the GCM tag.
* Guessing the key: 128 random bits. A wrong guess gets no answer at all. Guessing the PIN: see "Pairing with a PIN" above.
* Traffic analysis: packet sizes, timing and the discovery announcement (name and size) are visible.
* A device that is not paired yet shows its PIN to anyone standing next to the panel or the monitor, by design. Pair it right away.
* Denial of service by flooding the network is not prevented.
