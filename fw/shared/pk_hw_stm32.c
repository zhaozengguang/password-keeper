#include "pk/pk_hw.h"
#include "pk/pk_config.h"
#include "pk_regs.h"
#include "fw/main/display.h"
#include "fw/main/hid.h"
#include "fw/card/app.h"
#include <string.h>

#ifndef PK_MAIN_BOARD
#define PK_MAIN_BOARD 1
#endif

#if PK_MAIN_BOARD
#include "tusb.h"
#endif

static volatile uint32_t s_ms;

static void gpio_out(GPIO_TypeDef *g, uint8_t pin)
{
    g->MODER &= ~(3u << (pin * 2u));
    g->MODER |=  (1u << (pin * 2u));
}

static void gpio_in_pulldown(GPIO_TypeDef *g, uint8_t pin)
{
    g->MODER &= ~(3u << (pin * 2u));                 /* input */
    g->PUPDR &= ~(3u << (pin * 2u));
    g->PUPDR |=  (2u << (pin * 2u));                 /* pull-down */
}

static void gpio_af(GPIO_TypeDef *g, uint8_t pin, uint8_t af)
{
    uint8_t idx = (pin >= 8u) ? 1u : 0u;
    uint8_t shift = (uint8_t)((pin & 7u) * 4u);
    g->MODER &= ~(3u << (pin * 2u));
    g->MODER |=  (2u << (pin * 2u));
    g->AFR[idx] &= ~(0xFu << shift);
    g->AFR[idx] |=  ((uint32_t)af << shift);
}

static void gpio_set(GPIO_TypeDef *g, uint8_t pin, bool v)
{
    if (v) g->BSRR = (1u << pin);
    else   g->BSRR = (1u << (pin + 16u));
}

static uint32_t gpio_get(GPIO_TypeDef *g, uint8_t pin)
{
    return (g->IDR >> pin) & 1u;
}

void SysTick_Handler(void) { ++s_ms; }
#if PK_MAIN_BOARD
void OTG_FS_IRQHandler(void) { tud_int_handler(0u); }
#endif

uint32_t pk_hw_millis(void) { return s_ms; }
void pk_hw_delay_ms(uint32_t ms)
{
    uint32_t t = s_ms;
    while ((uint32_t)(s_ms - t) < ms) { __asm__ volatile ("nop"); }
}

static uint8_t spi1_xfer(uint8_t v)
{
    while (!(SPI1->SR & SPI_SR_TXE)) {}
    SPI1->DR = v;
    while (!(SPI1->SR & SPI_SR_RXNE)) {}
    return (uint8_t)SPI1->DR;
}

#if PK_MAIN_BOARD
static uint8_t spi2_xfer(uint8_t v)
{
    while (!(SPI2->SR & SPI_SR_TXE)) {}
    SPI2->DR = v;
    while (!(SPI2->SR & SPI_SR_RXNE)) {}
    return (uint8_t)SPI2->DR;
}
#endif

void pk_hw_board_init(bool main_board)
{
    RCC->AHB1ENR |= (1u << 0) | (1u << 1) | (1u << 2);  /* A,B,C */
    RCC->APB1ENR |= (1u << 14);                          /* SPI2 */
    RCC->APB2ENR |= (1u << 12);                          /* SPI1 */

    /* SPI1 is shared by the two designs:
     * - main board: SSD1306/MAX7219 display, PA2=RST and PA3=D/C;
     * - card board: W25Q32 SPI NOR, CS on PA4.
     */
    gpio_af(GPIOB, 3u, 5u); gpio_af(GPIOB, 4u, 5u); gpio_af(GPIOB, 5u, 5u);
    gpio_out(GPIOA, 4u);
    gpio_set(GPIOA, 4u, true);
    if (main_board) {
        gpio_out(GPIOA, 3u); gpio_out(GPIOA, 2u);
        gpio_set(GPIOA, 2u, false);
        pk_hw_delay_ms(1u);
        gpio_set(GPIOA, 2u, true);
    }
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_SPE | SPI_CR1_SSM | SPI_CR1_SSI |
                SPI_CR1_BR_DIV8;

    /* SPI2 card link pins.  Master clock is configured here; card slave is
     * configured only after pk_hw_link_start(), once card boot completes. */
    gpio_af(GPIOB, 13u, 5u); gpio_af(GPIOB, 14u, 5u); gpio_af(GPIOB, 15u, 5u);
    gpio_out(GPIOB, 12u); gpio_set(GPIOB, 12u, true);
    SPI2->CR1 = main_board ?
                (SPI_CR1_MSTR | SPI_CR1_SPE | SPI_CR1_SSM |
                 SPI_CR1_SSI | SPI_CR1_BR_DIV8) : 0u;

    /* PC0=CARD_DETECT, PC1=CARD_PWR_EN, PC2=TAMPER, PC4=CARD_IRQ */
    gpio_out(GPIOC, 1u);
    gpio_set(GPIOC, 1u, false);
    gpio_out(GPIOC, 4u);
    if (main_board) {
        /* PC5/PC6 = physical keyboard-layout selector (pull-downs: 00=us). */
        gpio_in_pulldown(GPIOC, 5u);
        gpio_in_pulldown(GPIOC, 6u);
    }

    /* PA5=LED, PA6..PA10 = UP/DOWN/OK/BACK/TYPE buttons */
    gpio_out(GPIOA, 5u);
    gpio_out(GPIOA, 6u); gpio_out(GPIOA, 7u); gpio_out(GPIOA, 8u);
    gpio_out(GPIOA, 9u); gpio_out(GPIOA, 10u);

    SYST->LOAD = (PK_SYSCLK_HZ / 1000u) - 1u;   /* 1 ms tick */
    SYST->VAL  = 0u;
    SYST->CTRL = (1u << 2) | (1u << 1) | 1u;

    if (main_board) {
#if PK_MAIN_BOARD
        pk_display_init();
        pk_hid_init();
#endif
    }
}

void pk_hw_spi_display_write(const uint8_t *data, size_t len, bool is_data)
{
    size_t i;
    if (!data) return;
    gpio_set(GPIOA, 3u, is_data);
    gpio_set(GPIOA, 4u, false);
    for (i = 0; i < len; ++i) (void)spi1_xfer(data[i]);
    while (SPI1->SR & SPI_SR_BSY) {}
    gpio_set(GPIOA, 4u, true);
}

void pk_hw_display_clear(void) { pk_display_show("", ""); }
void pk_hw_display_text(const char *l1, const char *l2) { pk_display_show(l1, l2); }

#if PK_MAIN_BOARD
void pk_hw_hid_send(const uint8_t report[PK_HID_REPORT_SIZE]) { pk_hid_send(report); }
#endif

pk_layout_t pk_hw_layout_select(void)
{
    uint8_t v = (uint8_t)((gpio_get(GPIOC, 5u) ? 1u : 0u) |
                          (gpio_get(GPIOC, 6u) ? 2u : 0u));
    return v < (uint8_t)PK_LAYOUT_COUNT ? (pk_layout_t)v : PK_LAYOUT_US;
}

bool pk_hw_card_detect(void) { return gpio_get(GPIOC, 0u) != 0u; }
void pk_hw_card_power(bool on) { gpio_set(GPIOC, 1u, on); }
bool pk_hw_tamper(void) { return gpio_get(GPIOC, 2u) != 0u; }

void pk_hw_link_start(void)
{
#if !PK_MAIN_BOARD
    /* The slave is intentionally silent until the SE/vault boot has succeeded. */
    SPI2->CR1 = 0u;
    SPI2->CR2 = SPI_CR2_RXNEIE;
    SPI2->CR1 = SPI_CR1_SPE | SPI_CR1_SSM | SPI_CR1_SSI | SPI_CR1_BR_DIV8;
    *(volatile uint32_t *)0xE000E104u |= (1u << 4);   /* NVIC ISER1, IRQ36 */
    SPI2->DR = 0u;
#endif
}
void pk_hw_led(bool on) { gpio_set(GPIOA, 5u, on); }

void *pk_hw_zero(void *p, size_t len)
{
    volatile uint8_t *v = (volatile uint8_t *)p;
    if (!v) return NULL;
    while (len--) *v++ = 0u;
    return p;
}

void pk_hw_ui_poll(pk_ui_event_t *ev)
{
    static uint32_t last;
    uint32_t cur = GPIOA->IDR & (0x1Fu << 6u);
    uint32_t pressed = cur & ~last;
    last = cur;
    ev->ev = PK_UI_NONE;
    ev->ch = 0;
    if (pk_hw_tamper()) { ev->ev = PK_UI_TAMPER; return; }
    if (!pressed) return;
    if (pressed & (1u << 6u))  ev->ev = PK_UI_UP;
    else if (pressed & (1u << 7u))  ev->ev = PK_UI_DOWN;
    else if (pressed & (1u << 8u))  ev->ev = PK_UI_OK;
    else if (pressed & (1u << 9u))  ev->ev = PK_UI_BACK;
    else if (pressed & (1u << 10u)) ev->ev = PK_UI_TYPE;
}

#if PK_MAIN_BOARD

pk_status_t pk_hw_flash_init(void) { return PK_ERR_SE; }
void pk_hw_flash_read(uint32_t off, void *buf, size_t len)
{
    (void)off; (void)buf; (void)len;
}
void pk_hw_flash_write(uint32_t off, const void *buf, size_t len)
{
    (void)off; (void)buf; (void)len;
}

#else

/* W25Q32JV SPI NOR. All bytes written by this driver are ciphertext. */
#define W25_CMD_WREN 0x06u
#define W25_CMD_RDSR 0x05u
#define W25_CMD_PP   0x32u
#define W25_CMD_SE   0x20u
#define W25_CMD_READ 0x03u
#define W25_CMD_RDID 0x9Fu
#define W25_SECTOR_SIZE 4096u
#define W25_PAGE_SIZE 256u

static bool s_flash_ready;

static void w25_cs(bool v) { gpio_set(GPIOA, 4u, v); }

static uint8_t w25_xfer(uint8_t v) { return spi1_xfer(v); }

static bool w25_wait(void)
{
    uint8_t sr;
    uint32_t t = 2000000u;
    do {
        w25_cs(false);
        w25_xfer(W25_CMD_RDSR);
        sr = w25_xfer(0xFFu);
        w25_cs(true);
        if (!(sr & 1u)) return true;
    } while (--t);
    return false;
}

static void w25_write_enable(void)
{
    w25_cs(false);
    w25_xfer(W25_CMD_WREN);
    w25_cs(true);
}

static void w25_addr(uint32_t addr)
{
    w25_xfer((uint8_t)(addr >> 16));
    w25_xfer((uint8_t)(addr >> 8));
    w25_xfer((uint8_t)addr);
}

static bool w25_erase_sector(uint32_t addr)
{
    if (!w25_wait()) return false;
    w25_write_enable();
    w25_cs(false);
    w25_xfer(W25_CMD_SE);
    w25_addr(addr);
    w25_cs(true);
    return w25_wait();
}

static bool w25_program_page(uint32_t addr, const uint8_t *src, size_t len)
{
    size_t i;
    if (!w25_wait()) return false;
    w25_write_enable();
    w25_cs(false);
    w25_xfer(W25_CMD_PP);
    w25_addr(addr);
    for (i = 0; i < len; ++i) w25_xfer(src[i]);
    w25_cs(true);
    return w25_wait();
}

pk_status_t pk_hw_flash_init(void)
{
    uint8_t id[3];
    s_flash_ready = false;
    if (!w25_wait()) return PK_ERR_SE;
    w25_cs(false);
    w25_xfer(W25_CMD_RDID);
    id[0] = w25_xfer(0xFFu);
    id[1] = w25_xfer(0xFFu);
    id[2] = w25_xfer(0xFFu);
    w25_cs(true);
    /* Winbond manufacturer plus W25Q32 device IDs. */
    if (id[0] != 0xEFu || (id[1] != 0x40u && id[1] != 0x60u) ||
        (id[2] != 0x16u && id[2] != 0x17u))
        return PK_ERR_SE;
    s_flash_ready = true;
    return PK_OK;
}

void pk_hw_flash_read(uint32_t off, void *buf, size_t len)
{
    uint8_t *dst = (uint8_t *)buf;
    uint32_t addr;
    size_t i;
    if (!s_flash_ready || !dst || off + len > PK_VAULT_FLASH_SIZE) return;
    addr = PK_VAULT_FLASH_BASE + off;
    w25_cs(false);
    w25_xfer(W25_CMD_READ);
    w25_addr(addr);
    for (i = 0; i < len; ++i) dst[i] = w25_xfer(0xFFu);
    w25_cs(true);
}

void pk_hw_flash_write(uint32_t off, const void *buf, size_t len)
{
    const uint8_t *src = (const uint8_t *)buf;
    uint32_t addr, end, sector;
    if (!s_flash_ready || !src || len == 0u || off + len > PK_VAULT_FLASH_SIZE)
        return;

    addr = PK_VAULT_FLASH_BASE + off;
    end = addr + len;
    for (sector = addr & ~(uint32_t)(W25_SECTOR_SIZE - 1u); sector < end;
         sector += W25_SECTOR_SIZE) {
        if (!w25_erase_sector(sector)) return;
    }

    while (len) {
        uint32_t page_end = (addr & ~(W25_PAGE_SIZE - 1u)) + W25_PAGE_SIZE;
        size_t chunk = len;
        if ((uint32_t)chunk > page_end - addr) chunk = page_end - addr;
        if (!w25_program_page(addr, src, chunk)) return;
        addr += (uint32_t)chunk;
        src += chunk;
        len -= chunk;
    }
}

#endif

#if PK_MAIN_BOARD

/* ---- main board: SPI2 master, two-phase framed transfer ------------------ */
pk_status_t pk_hw_spi_link_transfer(const uint8_t *tx, uint16_t tx_len,
                                    uint8_t *rx, uint16_t *rx_len)
{
    uint16_t i, n = 0;
    uint8_t lo, hi;
    if (!tx || !rx || !rx_len) return PK_ERR_BAD_PARAM;
    if (!pk_hw_card_detect()) return PK_ERR_NO_CARD;

    gpio_set(GPIOC, 4u, true);          /* assert request to the card */
    gpio_set(GPIOB, 12u, false);        /* CS low */
    (void)spi2_xfer((uint8_t)(tx_len & 0xFFu));
    (void)spi2_xfer((uint8_t)(tx_len >> 8));
    for (i = 0; i < tx_len; ++i) (void)spi2_xfer(tx[i]);
    while (SPI2->SR & SPI_SR_BSY) {}
    gpio_set(GPIOB, 12u, true);
    gpio_set(GPIOC, 4u, false);

    pk_hw_delay_ms(2u);                 /* card processes the frame */

    gpio_set(GPIOB, 12u, false);        /* second phase: read response */
    lo = spi2_xfer(0u);
    hi = spi2_xfer(0u);
    n = (uint16_t)(lo | ((uint16_t)hi << 8));
    if (n > PK_FRAME_MAX_SIZE) { gpio_set(GPIOB, 12u, true); return PK_ERR_SHORT; }
    for (i = 0; i < n; ++i) rx[i] = spi2_xfer(0u);
    while (SPI2->SR & SPI_SR_BSY) {}
    gpio_set(GPIOB, 12u, true);
    *rx_len = n;
    return PK_OK;
}

pk_status_t pk_hw_link_exchange(const uint8_t *req, uint16_t req_len,
                                uint8_t *rsp, uint16_t rsp_cap,
                                uint16_t *rsp_len)
{
    uint8_t wire[PK_FRAME_MAX_SIZE + 2u];
    uint8_t resp[PK_FRAME_MAX_SIZE];
    uint16_t got = 0;
    pk_status_t st;

    if (!req || !rsp || !rsp_len || req_len > PK_FRAME_MAX_SIZE)
        return PK_ERR_BAD_PARAM;
    wire[0] = (uint8_t)(req_len & 0xFFu);
    wire[1] = (uint8_t)(req_len >> 8);
    memcpy(wire + 2u, req, req_len);
    st = pk_hw_spi_link_transfer(wire, (uint16_t)(req_len + 2u), resp, &got);
    if (st != PK_OK) return st;
    if (got > rsp_cap) return PK_ERR_SHORT;
    memcpy(rsp, resp, got);
    *rsp_len = got;
    return PK_OK;
}

void pk_hw_link_slave_poll(void) { /* not used on the main board */ }

#else  /* ---- active storage card: SPI2 slave ------------------------------- */

static uint8_t  s_rx[PK_FRAME_MAX_SIZE + 2u];
static uint16_t s_rx_pos;
static uint16_t s_req_len;
static bool     s_req_ready;
static uint8_t  s_tx[PK_FRAME_MAX_SIZE + 2u];
static uint16_t s_tx_len;
static uint16_t s_tx_pos;

void SPI2_IRQHandler(void)
{
    uint8_t in = (uint8_t)SPI2->DR;
    uint8_t out = 0u;

    if (!s_req_ready) {
        if (s_rx_pos < sizeof(s_rx)) s_rx[s_rx_pos++] = in;
        if (s_rx_pos >= 2u) {
            uint16_t fl = (uint16_t)(s_rx[0] | ((uint16_t)s_rx[1] << 8));
            if (fl <= PK_FRAME_MAX_SIZE && s_rx_pos >= (uint16_t)(2u + fl)) {
                s_req_len = fl;
                s_req_ready = true;
            }
        }
    }
    if (s_tx_pos < s_tx_len) out = s_tx[s_tx_pos++];
    SPI2->DR = out;    /* preload the byte for the next master clock */
}

void pk_hw_link_slave_poll(void)
{
    uint8_t rsp[PK_FRAME_MAX_SIZE];
    uint16_t rlen = 0;
    pk_status_t st;

    if (!s_req_ready) return;
    st = pk_app_card_handle_frame(s_rx + 2u, s_req_len, rsp,
                                  (uint16_t)sizeof(rsp), &rlen);
    s_tx_len = 0u;
    s_tx_pos = 0u;
    if (st == PK_OK && rlen <= PK_FRAME_MAX_SIZE) {
        s_tx[0] = (uint8_t)(rlen & 0xFFu);
        s_tx[1] = (uint8_t)(rlen >> 8);
        memcpy(s_tx + 2u, rsp, rlen);
        s_tx_len = (uint16_t)(rlen + 2u);
    }
    s_rx_pos = 0u;
    s_req_ready = false;
    SPI2->DR = s_tx_len ? s_tx[0] : 0u;
    s_tx_pos = 1u;
}

pk_status_t pk_hw_spi_link_transfer(const uint8_t *tx, uint16_t tx_len,
                                    uint8_t *rx, uint16_t *rx_len)
{
    (void)tx; (void)tx_len; (void)rx; (void)rx_len;
    return PK_ERR_GENERIC;   /* a slave never initiates a transfer */
}

pk_status_t pk_hw_link_exchange(const uint8_t *req, uint16_t req_len,
                                uint8_t *rsp, uint16_t rsp_cap,
                                uint16_t *rsp_len)
{
    (void)req; (void)req_len; (void)rsp; (void)rsp_cap; (void)rsp_len;
    return PK_ERR_GENERIC;
}

#endif

