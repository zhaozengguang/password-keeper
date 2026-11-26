# Reference wiring

These are the GPIO assignments used by `fw/shared/pk_hw_stm32.c`. They are a
starting point for a two-board prototype, not a certified schematic.

## Main board - STM32F407

| Signal | Pin | Notes |
|---|---|---|
| SPI1 SCK / MISO / MOSI | PB3 / PB4 / PB5 | AF5, OLED or LED matrix |
| Display CS / D-C / RST | PA4 / PA3 / PA2 | active-low CS |
| SPI2 SCK / MISO / MOSI | PB13 / PB14 / PB15 | AF5, card link (master) |
| SPI2 CS (card select) | PB12 | active low |
| CARD_DETECT | PC0 | high when card inserted |
| CARD_PWR_EN | PC1 | master-controlled card rail; cold-starts card and waits for HELLO |
| TAMPER | PC2 | active high, routed to SE_B event input too |
| CARD_IRQ (request) | PC4 | card asserts before SPI response |
| Layout DIP bit0 / bit1 | PC5 / PC6 | internal pull-downs; 00=us, 01=uk, 10=de, 11=fr |
| Status LED | PA5 | |
| Buttons UP/DOWN/OK/BACK/TYPE | PA6/PA7/PA8/PA9/PA10 | active high, enable internal pull-downs |
| USB FS D-/D+ | PA11/PA12 | 1.5 kohm pull-up on D+ as required by PHY |
| SE_A I2C SCL/SDA | PB6/PB7 | I2C1, 400 kHz, ATECC608B addr 0xC0 |
| HSE | 8 MHz crystal | required for 168 MHz / 48 MHz USB |

## Active card - STM32F411

| Signal | Pin | Notes |
|---|---|---|
| SPI2 SCK / MISO / MOSI | PB13 / PB14 / PB15 | AF5, slave mode |
| SPI2 CS | PB12 | from main board |
| SPI1 SCK / MISO / MOSI | PB3 / PB4 / PB5 | AF5, W25Q32 NOR (master) |
| W25Q32 CS | PA4 | active low; holds only SE_B-encrypted data |
| SERIAL_EN switch | PA0 | physical gate; pull-down, high = receiver enabled |
| USART2 RX / TX | PA2 / PA3 | 115200 8N1 account-tuple ingress |
| CARD_IRQ (request) | PC4 | driven high before response phase |
| TAMPER | PC2 | active high |
| SE_B I2C SCL/SDA | PB6/PB7 | I2C1, 400 kHz |
| HSE | 8 MHz crystal | required for 96 MHz core clock |

The card is powered from the main board through a switched rail controlled by
`CARD_PWR_EN`. Insertion is detected mechanically via `CARD_DETECT` before power
is applied. The card has no independent supply or battery, so its SRAM (and the
noinit `.import_ram` area) is wiped whenever the master drops the rail.

## Secure-element event pins

Both ATECC608B parts should have their event/interrupt pin wired so that a tamper
event forces the device into a state where the LimitedUse key cannot be used.
The firmware additionally polls `TAMPER` and calls `pk_se_tamper_wipe()`.

## Display options

`PK_DISPLAY_SSD1306=1` (default) drives a 128x64 SPI OLED with the init sequence
in `fw/main/display.c`. Set `PK_DISPLAY_SSD1306=0` for a 4-module MAX7219 8x8 LED
matrix cascade; only the first text line is shown on the matrix.

## Prototype notes

* Add series resistors (22-100 ohm) on SPI lines if the ribbon is long.
* Decouple each MCU and each ATECC608 with 100 nF plus 1 uF bulk.
* The vault database lives only on the external W25Q32; the STM32F411 internal
  flash holds firmware only (see `fw/card/STM32F411.ld`).
* Wire `SERIAL_EN` (PA0) to a genuine physical switch, not a jumper left
  enabled: with the switch low the UART clock/enable is never activated.
