"""Reference implementation of the SmartPixel remote protocol crypto, used to produce the test vectors.

Run it to print the vectors that the firmware tests (test/remote/remote_test.cpp) and the Android tests check against.
"""
import hmac
import hashlib
import struct
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

MAGIC = 0x53


def derive(master, label, cnonce, snonce, sid):
    mac = hmac.new(master, label + cnonce + snonce + struct.pack(">I", sid), hashlib.sha256).digest()
    return mac[:16]


def seal(key, ptype, sid, ctr, message):
    header = bytes([MAGIC, ptype]) + struct.pack(">IQ", sid, ctr)
    nonce = struct.pack(">IQ", sid, ctr)
    return header + AESGCM(key).encrypt(nonce, message, header)


def open_packet(key, packet):
    header, body = packet[:14], packet[14:]
    nonce = header[2:14]
    return AESGCM(key).decrypt(nonce, body, header)


B32 = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"


def key_to_code(key):
    bits = "".join(f"{b:08b}" for b in key)
    bits += "0" * (-len(bits) % 5)
    chars = "".join(B32[int(bits[i:i + 5], 2)] for i in range(0, len(bits), 5))
    return "-".join(chars[i:i + 4] for i in range(0, len(chars), 4))


def vectors():
    master = bytes(range(16))
    cnonce = bytes(range(0x10, 0x18))
    snonce = bytes(range(0x20, 0x28))
    sid = 0x01020304
    k_c2s = derive(master, b"SPX1c2s", cnonce, snonce, sid)
    k_s2c = derive(master, b"SPX1s2c", cnonce, snonce, sid)
    ping = bytes([0x01, 0xAA, 0xBB, 0xCC, 0xDD])
    pong = bytes([0x81, 0xAA, 0xBB, 0xCC, 0xDD, 0, 0, 0, 5, 0xC8, 0x30, 0x00, 2])
    return {
        "master": master.hex(),
        "client_nonce": cnonce.hex(),
        "server_nonce": snonce.hex(),
        "sid": f"{sid:08x}",
        "key_to_device": k_c2s.hex(),
        "key_to_client": k_s2c.hex(),
        "ping_message": ping.hex(),
        "ping_packet_ctr1": seal(k_c2s, 3, sid, 1, ping).hex(),
        "pong_message": pong.hex(),
        "pong_packet_ctr7": seal(k_s2c, 4, sid, 7, pong).hex(),
        "code_of_master": key_to_code(master),
        "challenge": (bytes([MAGIC, 2]) + snonce + struct.pack(">I", sid)).hex(),
        "hello": (bytes([MAGIC, 1]) + cnonce).hex(),
    }


if __name__ == "__main__":
    for k, v in vectors().items():
        print(f"{k} = {v}")
