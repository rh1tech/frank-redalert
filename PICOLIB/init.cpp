// Modified for frank-redalert (RP2350 port), 2026. Changes are marked "frank-ra:".
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "pico/multicore.h"
#ifdef WIFI_ENABLED
#include "pico/cyw43_arch.h"
#endif

#include "config.h"
#include "driver/audio.h"
#include "display.h"
#include "mem.h"
#include "wifi_nina.h"
#ifdef FRANK_RA_BOARD
#include "ff.h" // frank-ra: frank-sdk's microSD and FatFs
#include "hardware/clocks.h"
#include "frank/platform.h"
#include "frank/storage.h"
#include "ui/ra_cfg.h"
#include "ui/ra_welcome.h"
#else
#include "psram.h"
#include "storage.h"
#include "fatfs/ff.h"
#endif

#include "picolib.h"

#ifndef FRANK_RA_BOARD
static FATFS fs;
#endif

extern const uint8_t asset_tall_font[];

#if defined(FRANK_RA_BOARD)
// frank-ra: the PSRAM is set up by frank-sdk at boot
#elif defined(ADAFRUIT_FRUIT_JAM)
#define PSRAM_CS_PIN 47
#elif defined(PIMORONI_PICO_PLUS2_RP2350)
#define PSRAM_CS_PIN PIMORONI_PICO_PLUS2_PSRAM_CS_PIN
#elif defined(PIMORONI_PICO_PLUS2_W_RP2350)
#define PSRAM_CS_PIN PIMORONI_PICO_PLUS2_W_PSRAM_CS_PIN
#elif defined(PIMORONI_TUFTY2350)
#define PSRAM_CS_PIN BW_PSRAM_CS
#elif defined(SOLDERPARTY_RP2350_STAMP_XL)
#define PSRAM_CS_PIN 8
#else
#error "No PSRAM CS!"
#endif

static void __not_in_flash_func(Core1_Main)()
{
    init_display_core1();
    multicore_fifo_push_blocking(0);
    while(true) __wfe();
}

// draws a line of text in the middle of the screen at 2x scale
static void Draw_Basic_Text(const char * str)
{
    // font data
    auto font_data = asset_tall_font + 8 + asset_tall_font[4];
    int char_w = asset_tall_font[5];
    int char_h = asset_tall_font[6];
    int spacing_y = asset_tall_font[7];
    auto char_w_variable = asset_tall_font + 8;

    const int height_bytes = (char_h + 7) / 8;
    const int char_size = char_w * height_bytes;

    // framebuffer
    auto framebuffer = get_framebuffer();

    // find start point
    int cursor_x = 0, cursor_y = 100 - char_h;

    for(auto str_ptr = str; *str_ptr; str_ptr++)
    {
        uint8_t chr_idx = *str_ptr & 0x7F;
        chr_idx = chr_idx < ' ' ? 0 : chr_idx - ' ';

        cursor_x += char_w_variable[chr_idx];
    }

    cursor_x = 160 - cursor_x;

    // draw it
    for(auto str_ptr = str; *str_ptr; str_ptr++)
    {
        // draw character
        uint8_t chr_idx = *str_ptr & 0x7F;
        chr_idx = chr_idx < ' ' ? 0 : chr_idx - ' ';

        const uint8_t *font_chr = &font_data[chr_idx * char_size];

        int char_width = char_w_variable[chr_idx];

        for(uint8_t y = 0; y < char_h; y++)
        {
            if(cursor_y + y < 0)
                continue;
    
            auto out_ptr = framebuffer + cursor_x + (cursor_y + y * 2) * 320;
    
            for(uint8_t x = 0; x < char_w; x++)
            {
                int bit = 1 << (y & 7);
                if (font_chr[x * height_bytes + y / 8] & bit)
                    out_ptr[0] = out_ptr[1] = out_ptr[320] = out_ptr[321] = 1;
        
                out_ptr += 2;
            }
        }

        // increment the cursor
        cursor_x += char_width * 2;
    }
}

static void Display_Loading_Message()
{
    memset(get_framebuffer(), 0, 320 * 200);

    // minimal palette
    uint8_t col[]{0, 0, 0, 63, 63, 63};
    set_screen_palette(col, 2);

    Draw_Basic_Text("Please Stand By...");

    // display it
    update_display(to_ms_since_boot(get_absolute_time()));

    // wait for DBI's late backlight enabling
    while(!display_render_needed()) __wfe();
    update_display(to_ms_since_boot(get_absolute_time()));
}

#ifdef FRANK_RA_BOARD
extern "C" uint32_t platform_init_clocks(void);
#endif

void Pico_Init(const char *basedir)
{
    pre_init_display();

#ifdef FRANK_RA_BOARD
    // frank-ra: clocks, PSRAM and the heap are up since frank-sdk's early
    // constructor; stdio, the console and the boot log here
    // (FRANK/platform/platform.c)
    platform_init_clocks();
    // the scan-out first: psx_video claims DMA channels 0 and 1, which
    // PIO-USB and the others would take otherwise (frank-sdk); then the
    // welcome screen on it for the rest of the boot (FRANK/ui/ra_welcome.cpp)
    init_display();
    frank_launch_core1(Core1_Main); // core 1 on frank-sdk's stack (main RAM)
    multicore_fifo_pop_blocking();
    welcome_init();
    welcome_log(WELCOME_TEXT, "%s, %u MHz", RA_BOARD_LABEL, (unsigned)(clock_get_hz(clk_sys) / 1000000));
#else
    stdio_init_all();

    size_t psramSize = psram_init(PSRAM_CS_PIN);
    printf("detected %i bytes PSRAM\n", psramSize);
    PSRAM_Alloc_Init();
#endif

    // reset fruit jam peripherals
#ifdef ADAFRUIT_FRUIT_JAM
    // wifi cs
    gpio_set_dir(ADAFRUIT_FRUIT_JAM_WIFI_CS_PIN, GPIO_OUT);
    gpio_put(ADAFRUIT_FRUIT_JAM_WIFI_CS_PIN, true);
    gpio_set_function(ADAFRUIT_FRUIT_JAM_WIFI_CS_PIN, GPIO_FUNC_SIO);

    gpio_set_dir(ADAFRUIT_FRUIT_JAM_PERIPH_RESET_PIN, GPIO_OUT);
    gpio_put(ADAFRUIT_FRUIT_JAM_PERIPH_RESET_PIN, 0);
    gpio_set_function(ADAFRUIT_FRUIT_JAM_PERIPH_RESET_PIN, GPIO_FUNC_SIO);
    sleep_ms(10);
    gpio_put(ADAFRUIT_FRUIT_JAM_PERIPH_RESET_PIN, 1);
#endif

#ifdef PIMORONI_TUFTY2350
    // comments say this is related to the RTC
    // but the display doesn't work without setting it...
    gpio_put(BW_SW_POWER_EN, true);
    gpio_set_dir(BW_SW_POWER_EN, true);
    gpio_set_function(BW_SW_POWER_EN, GPIO_FUNC_SIO);
#endif

#ifdef FRANK_RA_BOARD
    // frank-ra: frank-sdk's microSD (SPI or SDIO, as the board has it),
    // the welcome screen's errors until the game's data is there; the
    // board's settings (F12) from it
    welcome_wait_for_data();
    ra_cfg_load();
#elif defined(NO_SD_CARD)
    // init RAM filesystem if no SD card
    const int fsSize = 1024 * 1024;
    auto fsBuf = (uint8_t *)PSRAM_Alloc(fsSize);
    ram_storage_init(fsBuf, fsSize);

    auto res = f_mount(&fs, "", 1);

    if(res == FR_NO_FILESYSTEM)
    {
        printf("No filesystem found, formatting...\n");

        MKFS_PARM opts{};
        opts.fmt = FM_ANY | FM_SFD;
        auto res = f_mkfs("", &opts, fs.win, FF_MAX_SS);

        if(res != FR_OK)
        {
            printf("...failed! (%i)\n", res);
            return;
        }

        res = f_mount(&fs, "", 1);
    }
#else
    f_mount(&fs, "", 0);
#endif

    char buf[10];
    snprintf(buf, sizeof(buf), "/%s/", basedir);
    f_chdir(buf);

    Pico_Flash_Cache_Init();

    Pico_Input_Init();

#ifndef FRANK_RA_BOARD // frank-ra: done first
    init_display();
#endif
    init_audio();

#ifdef FRANK_RA_BOARD
    // frank-ra: core 1 runs since the welcome screen
    welcome_log(WELCOME_GOLD, "Starting Red Alert...");
#else
    multicore_launch_core1(Core1_Main);
    multicore_fifo_pop_blocking();

    Display_Loading_Message(); // frank-ra: not on the FRANK boards (drawn for a 320-wide screen)
#endif
}

void Pico_Wifi_Init(const char *ssid, const char *pass)
{
#ifdef WIFI_ENABLED
    if(cyw43_arch_init() != 0)
    {
        printf("cyw43_arch_init failed!\n");
        return;
    }

    cyw43_arch_enable_sta_mode();

    if(cyw43_arch_wifi_connect_timeout_ms(ssid, pass, CYW43_AUTH_WPA2_AES_PSK, 10000))
    {
        printf("failed to connect\n");
        return;
    }

    printf("wifi connected.\n");
#elif defined(WIFI_ESP32_NINA)

    nina_spi_init();

    if(!nina_connect_timeout(ssid, pass, 10000))
    {
        printf("failed to connect\n");
        return;
    }

    printf("wifi connected.\n");
#endif
}