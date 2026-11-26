# OLED UI screens

The UI is two lines of text and five buttons:

```text
UP | DOWN | OK | BACK | TYPE
```

## Main flows

```text
INSERT CARD
layout=us

CARD BOOT
WAIT READY

ENTER PIN
tries=10

SEARCH
OK=DOM T=TAG

DOMAIN
example.com 1/03

TAG
work 2/03

ACCOUNTS
web 1/02

user@example.com
T=GEN O=USE

GEN 1
UP=NEW OK=SAVE

GEN 2
UP=NEW OK=SAVE
```

## Search and account screens

### Search mode

```text
SEARCH
OK=DOM T=TAG
```

- OK: browse unique domains.
- TYPE: browse unique tags.

### Domain list

```text
DOMAIN
example.com 1/03
```

- UP/DOWN: select a domain.
- OK: list accounts under that domain.
- TYPE: list all accounts.
- BACK: return to search mode.

### Tag list

```text
TAG
work 2/03
```

- UP/DOWN: select a tag.
- OK/TYPE: search accounts with that tag.
- BACK: return to search mode.

### Account results

```text
example.com
web 1/02
```

- UP/DOWN: navigate results.
- OK/TYPE: open account action.
- BACK: return from search.

### Account action

```text
user@example.com
T=GEN O=USE
```

- OK: retrieve and type the existing password.
- TYPE: enter password generator.
- BACK: return to account results.

### Password generator

```text
GEN 1
UP=NEW OK=SAVE
```

- UP/DOWN: discard preview and generate another candidate.
- OK: save current candidate to encrypted vault, then type it.
- BACK: cancel and return to account action.

### Serial import confirm

Shown automatically when the card reports a valid staged tuple received while
the physical serial-enable switch was on:

```text
serial
O=UPSET B=DROP
```

- OK: encrypt the staged password and upsert `(domain, tag)` in the vault,
  then zeroize the RAM staging buffer.
- BACK/TYPE: drop the tuple; the buffer is zeroized and nothing is stored.
- Only tag/domain/account metadata appears on the OLED, never the password.

## Security notes

- The generated password itself is never shown on the OLED.
- The candidate buffer is zeroized after acceptance, typing, cancellation,
  lockout, or tamper handling.
- Only the accepted candidate is committed to flash.
