#ifndef PK_REGS_H
#define PK_REGS_H

#include <stdint.h>

/* Minimal STM32F4 register definitions used by pk_hw_stm32.c.  A production
 * board may replace this with the vendor CMSIS device header unchanged. */
#define PERIPH_BASE        0x40000000u
#define APB1PERIPH_BASE    (PERIPH_BASE + 0x00000u)
#define APB2PERIPH_BASE    (PERIPH_BASE + 0x10000u)
#define AHB1PERIPH_BASE    (PERIPH_BASE + 0x20000u)

#define RCC_BASE           (AHB1PERIPH_BASE + 0x3800u)
#define FLASH_R_BASE       (AHB1PERIPH_BASE + 0x3C00u)
#define GPIOA_BASE         (AHB1PERIPH_BASE + 0x0000u)
#define GPIOB_BASE         (AHB1PERIPH_BASE + 0x0400u)
#define GPIOC_BASE         (AHB1PERIPH_BASE + 0x0800u)
#define SPI1_BASE          (APB2PERIPH_BASE + 0x3000u)
#define SPI2_BASE          (APB1PERIPH_BASE + 0x3800u)
#define USART2_BASE        (APB1PERIPH_BASE + 0x4400u)
#define I2C1_BASE          (APB1PERIPH_BASE + 0x5400u)
#define SYSTICK_BASE       0xE000E010u

typedef struct {
    volatile uint32_t CR, PLLCFGR, CFGR, CIR, AHB1RSTR, AHB2RSTR, AHB3RSTR,
                      RESV0, APB1RSTR, APB2RSTR, RESV1, RESV2,
                      AHB1ENR, AHB2ENR, AHB3ENR, RESV3,
                      APB1ENR, APB2ENR, RESV4, RESV5,
                      AHB1LPENR, AHB2LPENR, AHB3LPENR, RESV6,
                      APB1LPENR, APB2LPENR, RESV7, RESV8,
                      BDCR, CSR, RESV9, RESV10, SSCGR, PLLI2SCFGR;
} RCC_TypeDef;

typedef struct {
    volatile uint32_t MODER, OTYPER, OSPEEDR, PUPDR, IDR, ODR, BSRR, LCKR, AFR[2];
} GPIO_TypeDef;

typedef struct {
    volatile uint32_t CR1, CR2, SR, DR, CRCPR, RXCRCR, TXCRCR, I2SCFGR, I2SPR;
} SPI_TypeDef;

typedef struct {
    volatile uint32_t ACR, KEYR, OPTKEYR, SR, CR, OPTCR, OPTCR1;
} FLASH_TypeDef;

typedef struct {
    volatile uint32_t CR1, CR2, OAR1, OAR2, DR, SR1, SR2, CCR, TRISE, FLTR;
} I2C_TypeDef;

typedef struct {
    volatile uint32_t SR, DR, BRR, CR1, CR2, CR3, GTPR;
} USART_TypeDef;

typedef struct {
    volatile uint32_t CTRL, LOAD, VAL, CALIB;
} SysTick_TypeDef;

#define RCC   ((RCC_TypeDef *)RCC_BASE)
#define FLASH ((FLASH_TypeDef *)FLASH_R_BASE)
#define GPIOA ((GPIO_TypeDef *)GPIOA_BASE)
#define GPIOB ((GPIO_TypeDef *)GPIOB_BASE)
#define GPIOC ((GPIO_TypeDef *)GPIOC_BASE)
#define SPI1  ((SPI_TypeDef *)SPI1_BASE)
#define SPI2  ((SPI_TypeDef *)SPI2_BASE)
#define I2C1  ((I2C_TypeDef *)I2C1_BASE)
#define USART2 ((USART_TypeDef *)USART2_BASE)
#define SYST  ((SysTick_TypeDef *)SYSTICK_BASE)

#define USART_SR_RXNE     (1u << 5)
#define USART_SR_ORE      (1u << 3)
#define USART_CR1_RE      (1u << 2)
#define USART_CR1_TE      (1u << 3)
#define USART_CR1_RXNEIE  (1u << 5)
#define USART_CR1_UE      (1u << 13)
#define RCC_APB1ENR_USART2 (1u << 17)
#define NVIC_ISER1        (*(volatile uint32_t *)0xE000E104u)
#define USART2_IRQn_BIT   (1u << 6) /* global IRQ 38 -> ISER1 bit 6 */

#define I2C_CR1_PE       (1u << 0)
#define I2C_CR1_START    (1u << 8)
#define I2C_CR1_STOP     (1u << 9)
#define I2C_CR1_ACK      (1u << 10)
#define I2C_SR1_SB       (1u << 0)
#define I2C_SR1_ADDR     (1u << 1)
#define I2C_SR1_BTF      (1u << 2)
#define I2C_SR1_BEC      (1u << 5)
#define I2C_SR1_RXNE     (1u << 6)
#define I2C_SR1_TXE      (1u << 7)
#define I2C_SR1_BERR     (1u << 8)
#define I2C_SR1_ARLO     (1u << 9)
#define I2C_SR1_AF       (1u << 10)
#define I2C_SR1_TIMEOUT  (1u << 14)
#define I2C_SR2_BUSY     (1u << 1)

#define SPI_CR1_MSTR   (1u << 2)
#define SPI_CR1_SPE    (1u << 6)
#define SPI_CR1_SSM    (1u << 9)
#define SPI_CR1_SSI    (1u << 8)
#define SPI_CR1_BR_DIV8 (2u << 3)
#define SPI_CR1_CPOL   (1u << 1)
#define SPI_CR1_CPHA   (1u << 0)
#define SPI_CR2_RXNEIE (1u << 6)
#define SPI_SR_TXE     (1u << 1)
#define SPI_SR_RXNE    (1u << 0)
#define SPI_SR_BSY     (1u << 7)

#endif /* PK_REGS_H */
