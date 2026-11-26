/*
 * STM32F4 I2C port required by CryptoAuthLib (lib/hal/atca_hal.h).  This file
 * is board code outside the vendor library; the vendored library itself is
 * compiled unmodified.
 */
#include "cryptoauthlib.h"
#include "hal/atca_hal.h"
#include "pk/pk_hw.h"
#include "pk_regs.h"

extern uint32_t SystemCoreClock;

#define PK_I2C_TIMEOUT  400000u

static uint8_t s_i2c_addr = 0xC0u;
static bool    s_i2c_ready;

static uint32_t apb1_clock_hz(void)
{
    uint32_t clk = SystemCoreClock ? SystemCoreClock : PK_SYSCLK_HZ;
#ifdef STM32F411xE
    return clk / 2u;
#else
    return clk / 4u;
#endif
}

static bool wait_sr1(uint32_t bit)
{
    uint32_t t = PK_I2C_TIMEOUT;
    while (!(I2C1->SR1 & bit)) {
        if (I2C1->SR1 & (I2C_SR1_BERR | I2C_SR1_ARLO | I2C_SR1_AF |
                         I2C_SR1_BEC | I2C_SR1_TIMEOUT))
            return false;
        if (!--t) return false;
    }
    return true;
}

static bool wait_sr2(uint32_t bit, bool expect_set)
{
    uint32_t t = PK_I2C_TIMEOUT;
    while (((I2C1->SR2 & bit) != 0u) != expect_set) {
        if (!--t) return false;
    }
    return true;
}

static bool i2c_start(void)
{
    I2C1->CR1 |= I2C_CR1_START;
    if (!wait_sr1(I2C_SR1_SB)) return false;
    return true;
}

static bool i2c_address(uint8_t rw)
{
    I2C1->DR = (uint32_t)(s_i2c_addr | rw);
    if (!wait_sr1(I2C_SR1_ADDR)) return false;
    (void)I2C1->SR1;
    (void)I2C1->SR2;
    return true;
}

static bool i2c_write_byte(uint8_t b)
{
    if (!wait_sr1(I2C_SR1_TXE)) return false;
    I2C1->DR = b;
    return true;
}

static uint8_t i2c_read_byte(void)
{
    if (!wait_sr1(I2C_SR1_RXNE)) return 0u;
    return (uint8_t)I2C1->DR;
}

static void i2c_stop(void)
{
    I2C1->CR1 |= I2C_CR1_STOP;
    (void)wait_sr2(I2C_SR2_BUSY, false);
}

static bool i2c_errors(void)
{
    uint32_t sr1 = I2C1->SR1;
    if (sr1 & (I2C_SR1_BERR | I2C_SR1_ARLO | I2C_SR1_AF |
               I2C_SR1_BEC | I2C_SR1_TIMEOUT)) {
        I2C1->SR1 = 0u;
        return true;
    }
    return false;
}

ATCA_STATUS hal_i2c_init(ATCAIface iface, ATCAIfaceCfg *cfg)
{
    uint32_t pclk, ccr;
    (void)iface;
    if (!cfg) return ATCA_BAD_PARAM;

    s_i2c_addr = (uint8_t)(cfg->atcai2c.address & 0xFEU);
    RCC->AHB1ENR |= (1u << 1);      /* GPIOB */
    RCC->APB1ENR |= (1u << 21);     /* I2C1 */

    /* PB6=SCL, PB7=SDA: alternate function 4, open-drain, internal pull-up. */
    GPIOB->MODER = (GPIOB->MODER & ~((3u << 12) | (3u << 14))) |
                   ((2u << 12) | (2u << 14));
    GPIOB->OTYPER |= (1u << 6) | (1u << 7);
    GPIOB->PUPDR = (GPIOB->PUPDR & ~((3u << 12) | (3u << 14))) |
                   ((1u << 12) | (1u << 14));
    GPIOB->AFR[0] = (GPIOB->AFR[0] & ~((0xFu << 24) | (0xFu << 28))) |
                    (4u << 24) | (4u << 28);

    I2C1->CR1 = 0u;
    pclk = apb1_clock_hz();
    I2C1->CR2 = (pclk / 1000000u) & 0x3Fu;
    ccr = pclk / (2u * 100000u);
    if (ccr < 4u) ccr = 4u;
    I2C1->CCR = ccr;
    I2C1->TRISE = ((pclk / 1000000u) + 1u) & 0x1Fu;
    I2C1->CR1 = I2C_CR1_PE | I2C_CR1_ACK;
    s_i2c_ready = true;
    return ATCA_SUCCESS;
}

ATCA_STATUS hal_i2c_post_init(ATCAIface iface)
{
    (void)iface;
    return s_i2c_ready ? ATCA_SUCCESS : ATCA_GEN_FAIL;
}

ATCA_STATUS hal_i2c_send(ATCAIface iface, uint8_t word_address,
                         uint8_t *txdata, int txlength)
{
    int i;
    (void)iface;
    if (!s_i2c_ready || (!txdata && txlength > 0) || txlength < 0)
        return ATCA_BAD_PARAM;

    while (!wait_sr2(I2C_SR2_BUSY, false)) {
        I2C1->CR1 |= I2C_CR1_STOP;
    }
    if (!i2c_start() || !i2c_address(0u)) goto fail;
    for (i = 0; i < txlength; ++i) {
        if (!i2c_write_byte(txdata[i])) goto fail;
    }
    (void)wait_sr1(I2C_SR1_BTF);
    i2c_stop();
    if (i2c_errors()) return ATCA_GEN_FAIL;
    (void)word_address;
    return ATCA_SUCCESS;

fail:
    i2c_stop();
    (void)i2c_errors();
    return ATCA_GEN_FAIL;
}

ATCA_STATUS hal_i2c_receive(ATCAIface iface, uint8_t word_address,
                            uint8_t *rxdata, uint16_t *rxlength)
{
    uint16_t i, n;
    (void)iface;
    if (!s_i2c_ready || !rxdata || !rxlength || *rxlength == 0u)
        return ATCA_BAD_PARAM;
    n = *rxlength;

    if (word_address != 0u) {
        if (!i2c_start() || !i2c_address(0u) || !i2c_write_byte(word_address))
            goto fail;
        (void)wait_sr1(I2C_SR1_BTF);
    }
    if (!i2c_start() || !i2c_address(1u)) goto fail;

    I2C1->CR1 |= I2C_CR1_ACK;
    for (i = 0u; i < n; ++i) {
        if (i == (uint16_t)(n - 1u)) I2C1->CR1 &= ~I2C_CR1_ACK;
        rxdata[i] = i2c_read_byte();
    }
    i2c_stop();
    if (i2c_errors()) return ATCA_GEN_FAIL;
    return ATCA_SUCCESS;

fail:
    i2c_stop();
    (void)i2c_errors();
    return ATCA_GEN_FAIL;
}

/* atwake()/atidle()/atsleep() are handled by the upper layer.  Options are
 * accepted as no-ops so the generic command-execution state machine can run. */
ATCA_STATUS hal_i2c_control(ATCAIface iface, uint8_t option,
                            void *param, size_t paramlen)
{
    (void)iface; (void)option; (void)param; (void)paramlen;
    return ATCA_SUCCESS;
}

ATCA_STATUS hal_i2c_release(void *hal_data)
{
    (void)hal_data;
    I2C1->CR1 = 0u;
    s_i2c_ready = false;
    return ATCA_SUCCESS;
}

void hal_delay_ms(uint32_t delay)
{
    pk_hw_delay_ms(delay);
}

void hal_delay_us(uint32_t delay)
{
    /* The SysTick clock has 1 ms resolution.  Round short waits up to one tick;
     * ATECC timing is far more conservative than this. */
    pk_hw_delay_ms(delay ? ((delay + 999u) / 1000u) : 0u);
}
