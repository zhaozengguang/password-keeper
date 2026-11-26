/*
 * Minimal clock initialisation for the two STM32F4 targets.
 *
 * Both boards are assumed to have an 8 MHz HSE crystal (the usual
 * Discovery/Nucleo configuration).  PLL settings:
 *   MAIN  STM32F407: 8 MHz / 8 * 336 / 2 = 168 MHz, USB Q = 7 -> 48 MHz
 *   CARD  STM32F411: 8 MHz / 8 * 192 / 2 =  96 MHz, USB Q = 4 -> 48 MHz
 *
 * No vendor HAL is used here; this file is deliberately small so the crypto
 * and USB stacks remain the only substantial vendor components (req. 9).
 */
#include <stdint.h>
#include "pk/pk_config.h"
#include "pk_regs.h"

#define PWR_BASE          0x40007000u
#define PWR_CR_VOS        (1u << 15)   /* STM32F407 scale 1, required >144 MHz */

#define RCC_CR_HSEON      (1u << 16)
#define RCC_CR_HSERDY     (1u << 17)
#define RCC_CR_PLLON      (1u << 24)
#define RCC_CR_PLLRDY     (1u << 25)
#define RCC_PLLCFGR_PLLSRC (1u << 22)
#define RCC_CFGR_SW_PLL   (2u << 0)
#define RCC_CFGR_SWS_PLL  (2u << 2)
#define RCC_CFGR_SWS_MASK (3u << 2)
#define FLASH_ACR_LATENCY_MASK (7u << 0)

typedef struct {
    volatile uint32_t CR, CSR, CCR, CWCR;
} pwr_regs_t;

#define PWR ((pwr_regs_t *)PWR_BASE)

uint32_t SystemCoreClock = 16000000u;

static void set_pll(uint32_t pllcfgr, uint32_t apb1_div, uint32_t flash_latency)
{
    uint32_t timeout;

    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY_MASK) | flash_latency |
                 (1u << 8) | (1u << 9) | (1u << 10);

#ifdef STM32F407xx
    PWR->CR |= PWR_CR_VOS;
#endif

    RCC->CR |= RCC_CR_HSEON;
    timeout = 200000u;
    while (!(RCC->CR & RCC_CR_HSERDY) && --timeout) { }
    if (!(RCC->CR & RCC_CR_HSERDY)) return;   /* HSE absent: stay on HSI */

    RCC->PLLCFGR = pllcfgr;
    RCC->CR |= RCC_CR_PLLON;
    timeout = 200000u;
    while (!(RCC->CR & RCC_CR_PLLRDY) && --timeout) { }
    if (!(RCC->CR & RCC_CR_PLLRDY)) return;

    /* HPRE = /1, PPRE1 = apb1_div, PPRE2 = /2. */
    RCC->CFGR = (RCC->CFGR & ~((0xFu << 4) | (7u << 10) | (7u << 13))) |
                (apb1_div << 10) | (4u << 13);
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SWS_MASK) | RCC_CFGR_SW_PLL;
    timeout = 200000u;
    while ((RCC->CFGR & RCC_CFGR_SWS_MASK) != RCC_CFGR_SWS_PLL && --timeout) { }

    if ((RCC->CFGR & RCC_CFGR_SWS_MASK) == RCC_CFGR_SWS_PLL)
        SystemCoreClock = PK_SYSCLK_HZ;
}

void SystemInit(void)
{
    /* Enable FPU: CPACR CP10/CP11 = full access. */
    *(volatile uint32_t *)0xE000ED88u |= (0xFu << 20);
    __asm__ volatile ("dsb\n" "isb\n");

#ifdef STM32F411xE
    /* M=8, N=192, P=/2, Q=/4  ->  96 MHz core, 48 MHz USB. APB1 /2. */
    set_pll((8u << 0) | (192u << 6) | (0u << 16) |
            (1u << 22) | (4u << 24), 4u, 3u);
#else
    /* M=8, N=336, P=/2, Q=/7  -> 168 MHz core, 48 MHz USB. APB1 /4. */
    set_pll((8u << 0) | (336u << 6) | (0u << 16) |
            (1u << 22) | (7u << 24), 5u, 5u);
#endif
}
