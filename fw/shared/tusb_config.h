#ifndef _TUSB_CONFIG_H_
#define _TUSB_CONFIG_H_

#include "pk/pk_config.h"

#define CFG_TUSB_MCU              OPT_MCU_STM32F4
#define CFG_TUSB_RHPORT0_MODE     OPT_MODE_DEVICE
#define CFG_TUSB_OS               OPT_OS_NONE
#define CFG_TUD_ENABLED           1
#define CFG_TUD_MAX_SPEED         OPT_MODE_FULL_SPEED
#define CFG_TUD_ENDPOINT0_SIZE    64
#define CFG_TUD_HID               1
#define CFG_TUD_HID_EP_BUFSIZE    16
#define CFG_TUD_CDC               0
#define CFG_TUD_MSC               0
#define CFG_TUD_VENDOR            0

#define BOARD_DEVICE_RHPORT_NUM   0
#define BOARD_DEVICE_RHPORT_SPEED OPT_MODE_FULL_SPEED

#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN        __attribute__((aligned(4)))

#endif /* _TUSB_CONFIG_H_ */
