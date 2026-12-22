#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"
#include "pico/time.h"
#include "hardware/watchdog.h"

// USB-related
#include "bsp/board.h"
#include "tusb_config.h"

// Standalone development target. Core 1 stays parked in ROM.
// See docs/upstream-bus.c.txt for the original GPIO loop and pin map.
#include "session.h"
#include "volume.h"
#include "tusb.h"

#define LED_INT 25
#define FLASH_CS_PIN 1
_Static_assert(PICO_FLASH_SIZE_BYTES == FLASH_BYTES &&
               FLASH_SECTOR_SIZE == SECTOR && FLASH_PAGE_SIZE == PAGE_BYTES,
               "original 2 MiB Pico required");

static Session session;
static Volume usb;
static Led led;
static bool fault;

const uint8_t *flash_at(uint32_t offset) {
    return (const uint8_t *)(XIP_BASE + offset);
}

static bool program(uint32_t offset, const uint8_t *data, unsigned size) {
    gpio_put(LED_INT,true);
    uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(offset, size == PAGE_BYTES ? SECTOR : PAK_SIZE);
    flash_range_program(offset, data, size);
    restore_interrupts(ints);
    bool ok = memcmp(flash_at(offset),data,size) == 0;
    fault = !ok;
    gpio_put(LED_INT,fault);
    return ok;
}

bool store_bank(unsigned bank, const uint8_t *image) {
    uint32_t offset;
    return bank_offset(bank,&offset) && program(offset,image,PAK_SIZE);
}

// Very funny function to get the state of the bootsel button.
// Needs to be in RAM.
uint32_t __no_inline_not_in_flash_func( getBootSelButton() ) {
  // Not interrupt-safe.
  uint32_t ints = save_and_disable_interrupts();

  // High-Z to Flash CS
  hw_write_masked( &ioqspi_hw->io[ FLASH_CS_PIN ].ctrl,
    GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS );

  // Sleep function is in Flash (which is not working now), so we just
  // count up a bit.
  for ( volatile int32_t i = 0; i < 3000; ++i );

  // Read out the button state.
  uint32_t b = !( sio_hw->gpio_hi_in & ( 1u << FLASH_CS_PIN ) );

  // Enable the CS pin again.
  hw_write_masked( &ioqspi_hw->io[ FLASH_CS_PIN ].ctrl,
    GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS );

  // Restore interrupts.
  restore_interrupts ( ints );

  return b;
}


static uint32_t millis_now(void) {
    return (uint32_t)to_ms_since_boot(get_absolute_time());
}

Volume *usb_volume(void) {
    return &usb;
}

void tud_mount_cb(void) {
    // A second configuration after a USB reset cannot resume a partial image.
    if (usb.writable && usb.covered && !usb.committed) usb.failed = true;
}

void tud_umount_cb(void) {
    usb.ejected = true;
}

static void enter_usb(Action mode) {
    if (!mount_volume(&usb, mode == RESTORE, session.choice.bank)) {
        fault = true;
        return;
    }
    gpio_put(LED_INT,false);
    board_init();
    tusb_init();
    bool resetting = false;
    uint32_t done = 0;
    while (true) {
        tud_task();
        if (usb.committed && !resetting) {
            done = millis_now();
            resetting = true;
        }
        if (resetting && millis_now() - done >= 500) {
            watchdog_reboot(0,0,1);
            while (true) tight_loop_contents();
        }
    }
}

int main(void) {
    set_sys_clock_khz(250000, true);
    gpio_init(LED_INT);
    gpio_set_dir(LED_INT, GPIO_OUT);
    fault = !start_session(&session,flash_at);
    Selection *choice = &session.choice;
    indicate(&led, choice->bank, NONE, millis_now());
    Button button = {0};
    while (true) {
        if (fault || session.overflow) {
            gpio_put(LED_INT,true);
            continue;
        }
        bool down = getBootSelButton();
        uint32_t now = millis_now();
        Action a = sample(&button,down,now);
        if (a) request(&session,a);
        Action completed = advance(&session,now,flash_at);
        if (completed == BACKUP || completed == RESTORE) enter_usb(completed);
        else if (completed) indicate(&led,choice->bank,completed,now);
        // Avoid interrupting an observed press with a metadata erase.
        if (!down && !button.down && !button.count && due(choice,now)) {
            uint8_t page[PAGE_BYTES];
            encode(page,choice->bank);
            if (program(META,page,sizeof page)) choice->saved = choice->bank;
        }
        // Retire completed patterns before the millisecond counter wraps.
        if (now - led.start > 2 * SLOW * FOLDERS + SLOW + 2 * FAST * PACKS_PER_FOLDER)
            led = (Led){0};
        gpio_put(LED_INT,light(&led,fault || session.dirty,now));
    }
}
