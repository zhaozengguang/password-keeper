/*
 * Card-side serial tuple ingress. The UART interrupt performs only one action:
 * append received bytes to a fixed noinit RAM section. Packet parsing, CRC and
 * vault upsert are deliberately handled later by application code.
 */
#include "pk/pk_hw.h"
#include "pk/pk_config.h"
#include "pk/pk_protocol.h"
#include "pk_regs.h"
#include <string.h>

#ifndef PK_MAIN_BOARD
#define PK_MAIN_BOARD 1
#endif

#if !PK_MAIN_BOARD

extern uint32_t SystemCoreClock;

/* Placed in the linker's NOLOAD .import_ram region. */
static volatile uint8_t s_import_ram[PK_IMPORT_RAM_SIZE]
    __attribute__((section(".import_ram"), aligned(4)));
static volatile uint32_t s_import_len;

/* Shared between set_enabled()/take(): tracks whether the UART is live. */
static bool s_serial_enabled_state;

static void serial_gpio_init(void)
{
    RCC->AHB1ENR |= (1u << 0);      /* GPIOA */
    RCC->APB2ENR |= (1u << 1);      /* AFIO for pull config, harmless if set */

    /* PA0: physical serial-enable switch, pull-down. */
    GPIOA->MODER &= ~(3u << 0);
    GPIOA->PUPDR &= ~(3u << 0);
    GPIOA->PUPDR |=  (2u << 0);

    /* PA2=USART2_RX, PA3=USART2_TX, alternate function 7. */
    GPIOA->MODER = (GPIOA->MODER & ~((3u << 4) | (3u << 6))) |
                   ((2u << 4) | (2u << 6));
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~((0xFu << 8) | (0xFu << 12))) |
                    (7u << 8) | (7u << 12);
}

void USART2_IRQHandler(void)
{
    uint32_t sr = USART2->SR;

    if (sr & (USART_SR_RXNE | USART_SR_ORE)) {
        uint8_t byte = (uint8_t)USART2->DR; /* clears RXNE/ORE */
        if (sr & USART_SR_RXNE) {
            uint32_t len = s_import_len;
            if (len < PK_IMPORT_RAM_SIZE) {
                s_import_ram[len] = byte;
                s_import_len = len + 1u;
            }
        }
    }
}

bool pk_hw_serial_switch_enabled(void)
{
    return (GPIOA->IDR & (1u << 0)) != 0u;
}

void pk_hw_serial_set_enabled(bool enabled)
{
    static bool initialized;

    if (s_serial_enabled_state == enabled) return;
    s_serial_enabled_state = enabled;

    if (enabled) {
        if (!initialized) {
            serial_gpio_init();
            RCC->APB1ENR |= RCC_APB1ENR_USART2;
            initialized = true;
        }

        USART2->CR1 = 0u;
        {
            uint32_t pclk = SystemCoreClock ? SystemCoreClock : PK_SYSCLK_HZ;
            uint32_t apb1 = pclk / 2u;  /* STM32F411 card clock configuration */
            USART2->BRR = (apb1 + (PK_SERIAL_BAUD / 2u)) / PK_SERIAL_BAUD;
        }
        USART2->CR1 = USART_CR1_RE | USART_CR1_TE |
                      USART_CR1_RXNEIE | USART_CR1_UE;
        NVIC_ISER1 |= USART2_IRQn_BIT;
    } else {
        USART2->CR1 = 0u;
    }
}

size_t pk_hw_serial_pending(void)
{
    return (size_t)s_import_len;
}

pk_status_t pk_hw_serial_take(void *out, size_t cap, size_t *len)
{
    size_t n;
    uint8_t *dst = (uint8_t *)out;

    if (!dst || !len) return PK_ERR_BAD_PARAM;

    /* Stop the ISR briefly so the noinit buffer cannot change during take. */
    USART2->CR1 &= ~USART_CR1_UE;
    n = (size_t)s_import_len;
    if (n == 0u) {
        if (s_serial_enabled_state) USART2->CR1 |= USART_CR1_UE;
        *len = 0u;
        return PK_ERR_NOT_FOUND;
    }
    if (n > cap) n = cap;

    memcpy(dst, (const void *)s_import_ram, n);
    pk_hw_zero((void *)s_import_ram, PK_IMPORT_RAM_SIZE);
    s_import_len = 0u;
    *len = n;
    if (s_serial_enabled_state) USART2->CR1 |= USART_CR1_UE;
    return PK_OK;
}

#else

bool pk_hw_serial_switch_enabled(void) { return false; }
void pk_hw_serial_set_enabled(bool enabled) { (void)enabled; }
size_t pk_hw_serial_pending(void) { return 0u; }
pk_status_t pk_hw_serial_take(void *out, size_t cap, size_t *len)
{
    (void)out; (void)cap;
    if (len) *len = 0u;
    return PK_ERR_NO_CARD;
}

#endif
