# Wire and HID protocols

## SPI frame (main master -> card slave)

```
offset 0  1  2      3     4      5      6      7      8      9
        M0 M1 ver   cmd   seq_lo seq_hi len_lo len_hi flags status
offset 10 .. 10+len-1              payload
offset 10+len, 10+len+1            CRC16-CCITT (LE)
```

* `M0 M1 = 'P' 'K'`, `ver = 1`.
* CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) over header + payload.
* `flags`: `ENC=0x01`, `RSP=0x02`, `ERROR=0x04`.
* `len` is the payload length; when `ENC` is set it includes the trailing
  16-byte GCM tag. AAD is the 10-byte header; the sequence number is therefore
  authenticated and cannot be replayed.
* IV = `base_iv XOR (seq folded into bytes 8..11)`; see `pk_link_iv()`.
* Transactions are strictly request/response with matching `seq`. A mismatch
  returns `PK_ERR_SEQ` and the link is considered corrupted.

Two length-prefixed bytes are sent before the frame on SPI2 so the slave knows
how much to clock; the card replies with its own two-byte prefix.

## Commands

| Code | Name | Direction | Purpose |
|---|---|---|---|
| 0x01 | HELLO | main->card | idempotent boot/reset probe; actual lock state and card metadata |
| 0x02 | ATTEST | main->card | signs challenge with `SE_B_CARD_ID` |
| 0x03 | ECDH | main->card | exchanges public keys and IV; installs GCM key |
| 0x10 | PIN_BEGIN | main->card | returns nonce + remaining attempts |
| 0x11 | PIN_VERIFY | main->card | CheckMac inside SE_B |
| 0x12 | PIN_CHANGE | - | reserved |
| 0x20 | LIST | main->card | unique domains |
| 0x21 | LOOKUP | main->card | exact domain+tag password |
| 0x22 | PUT | main->card | create/update domain/tag/account record |
| 0x23 | DEL | main->card | delete exact domain/tag |
| 0x24 | TAGS | main->card | unique tags |
| 0x25 | ACCOUNTS | main->card | accounts in one domain |
| 0x26 | SEARCH | main->card | search domain/tag/account query |
| 0x30 | GEN_BEGIN | main->card | generate first password candidate |
| 0x31 | GEN_NEXT | main->card | generate another candidate |
| 0x32 | GEN_ACCEPT | main->card | commit and return metadata |
| 0x33 | GEN_CANCEL | main->card | discard current draft |
| 0x40 | IMPORT_INFO | main->card | staged serial tuple metadata (never the password) |
| 0x41 | IMPORT_COMMIT | main->card | encrypt + upsert staged tuple into vault |
| 0x42 | IMPORT_DROP | main->card | zeroize staged tuple without storing |
| 0x2E | STATUS | main->card | MAC-protected failure counter |
| 0x2F | WIPE | main->card | DeriveKey roll + data-zone lock |

## Serial account-tuple ingress (req. 4.3)

Card USART2, 115200 8N1, receiver gated by the physical PA0 switch. One fixed
`pk_import_pkt_t` is sent per upsert (no batching, no protocol, no replies):

```text
offset 0..1    magic  = 0x4D49 ('I','M')
offset 2..3    size   = sizeof(pk_import_pkt_t) = 214
offset 4..67   domain (NUL-padded, PK_DOMAIN_MAX)
offset 68..91  tag    (PK_TAG_MAX)
offset 92..147 account name (PK_ACCOUNT_NAME_MAX)
offset 148..211 password, cleartext (PK_PASSWORD_MAX)
offset 212..213 crc16 over offsets 0..211 (LE)
```

The ISR only appends bytes to the noinit `.import_ram` section. After PIN
unlock, the card validates the packet, stages it in RAM, zeroes the receive
area, and the main board asks the user to confirm (`IMPORT_COMMIT`) or discard
(`IMPORT_DROP`). `IMPORT_INFO` reveals only domain/tag/account, never the
password. All paths that lose the tuple zeroize the staging buffer; cleartext
never reaches any flash device.

## Card boot/power handshake

The removable card has no independent supply. The master performs:

```text
detect -> power off 10 ms -> power on -> stable 25 ms
       -> poll HELLO every 25 ms until success or 2 s timeout
```

Every failed probe resets the master's pre-session sequence. Every received HELLO
also resets the card's pre-session sequence. Once an authenticated session is
established, sequence checking and GCM replay protection remain strict.

If the card does not respond, the master powers it down and returns
`PK_ERR_NO_CARD`; it does not proceed to attestation or PIN entry.

## Account and generator payloads

An account is identified by `(normalized domain, tag)`. The search response
carries up to three:

```c
typedef struct {
    char     domain[PK_DOMAIN_MAX];
    char     tag[PK_TAG_MAX];
    char     account[PK_ACCOUNT_NAME_MAX];
    uint8_t  flags;
    uint8_t  length;
    uint8_t  charset;
    uint8_t  reserved;
    uint32_t version;
} pk_account_entry_t;
```

Generator commands use:

```text
GEN_BEGIN  : domain + tag
GEN_NEXT   : no payload (server-side current draft)
GEN_ACCEPT : domain + tag
GEN_CANCEL : no payload
```

The card’s draft state is tied to the authenticated session. HELLO, ECDH, WIPE
and power-off reset cancel it.

Account response plaintext is capped at:

```c
PK_FRAME_MAX_PLAIN_PAYLOAD == PK_FRAME_MAX_PAYLOAD - 16
```

The 16-byte allowance is for the AES-GCM tag added after ECDH.

## USB HID

The device exposes only report ID 1: an 8-byte boot-keyboard **input** report
(`modifiers, reserved, six usage IDs`). The descriptor deliberately has no
vendor collection, Feature Report or Output Report: USB is an output-only
keyboard interface and host software cannot configure the device (req. 10).

The host keyboard layout is selected by two physical GPIOs, PC5/PC6:

```
PC6 PC5
 0   0  us
 0   1  uk
 1   0  de
 1   1  fr
```

The selected value is persisted in `SE_A_UI_STATE` at boot.

## Status codes

`pk_status_str()` in `src/common/pk_status.c` maps the `pk_status_t` enum
(including `PK_ERR_TAMPER`, `PK_ERR_COUNTER_DESYNC`, `PK_ERR_GCM_TAG`) to display
strings. The same enum is carried in the frame header `status` byte.
