#pragma once
#define IRAM_ATTR
#define DRAM_ATTR
#define EXT_RAM_BSS_ATTR
#define EXT_RAM_ATTR
#define DMA_ATTR __attribute__((aligned(4)))
#define WORD_ALIGNED_ATTR __attribute__((aligned(4)))
#define FORCE_INLINE_ATTR static inline __attribute__((always_inline))
// Kept in their own sections so a reboot can keep or scramble them the way the
// chip's RTC memory does.
#define RTC_NOINIT_ATTR __attribute__((section("rtc_noinit")))
#define RTC_DATA_ATTR __attribute__((section("rtc_data")))
#define RTC_FAST_ATTR RTC_DATA_ATTR
