# sht4x

Temperature and humidity driver for the Sensirion SHT4x, on I2C.

Portable C99 driver for the Sensirion SHT4x family (SHT40, SHT41, SHT43 and SHT45: temperature, in degrees Celsius,
and relative humidity, in %RH). The core has no platform headers: everything it needs from the platform comes through the interfaces that the caller fills in.

## Platforms

- **Any platform:** the core in `src/` and `include/` is plain C99. To use it, implement the interfaces described in
  the contract of `include/sht4x.h` (the bus transfer function and `delay_ms`) and pass them to `sht4x_init`.
- **ESP-IDF only:** this repository is also an ESP-IDF component (`CMakeLists.txt` and `idf_component.yml`), and
  `examples/esp_idf` is an ESP-IDF project that uses it. The interfaces for ESP-IDF come from a separate adapter
  component, which the example takes as a dependency. None of this is needed on other platforms.

## Chip and datasheet

Sensirion, Datasheet SHT4x, version 7.3 (June 2026), checked on 2026-11-30.

The chip has no registers: it takes one-byte commands and answers with words that carry a CRC. Each call to
`sht4x_read()` sends the command "measure with high precision", waits for the chip (which answers a NACK to a read
while it measures), checks the CRC and converts the two signals with the formulas of the datasheet; the humidity is
limited to 0 to 100 %RH. The init resets the chip and reads its serial number, which is also the proof that the chip
is there. The heater and the faster, less precise measurements are not used.

## Buses

- I2C: address 0x44, 0x45 or 0x46, which depends on the part number (datasheet section 9); up to 1 MHz (fast mode
  plus). Not validated on hardware yet.

## What your application must provide

Pins, pull-up resistors, power and interrupt lines belong to your application, not to the library. For this chip, from the
datasheet: supply from 1.08 to 3.6 V (3.3 V typical), and pull-up resistors on SDA and SCL (the minimum value depends
on the supply, table 4). The chip has no address pin, no interrupt pin and no reset pin.

## Example (ESP-IDF)

The example below uses the ESP-IDF adapter; on another platform, only the lines that fill the interfaces change.

```c
#include <stdio.h>

#include "adapter.h"
#include "sht4x.h"

void app_main(void)
{
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = GPIO_NUM_8,
        .scl_io_num = GPIO_NUM_9,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t i2c_bus = NULL;
    adapter_i2c_t bus = {0};
    sht4x_t dev = {0};
    sht4x_data_t data = {0};

    if (i2c_new_master_bus(&bus_config, &i2c_bus) != ESP_OK ||
        adapter_i2c_init(&bus, i2c_bus, SHT4X_I2C_ADDR_DEFAULT, 400000U, ADAPTER_I2C_TIMEOUT_DEFAULT_MS) != ESP_OK) {
        printf("bus not created\n");
        return;
    }

    sht4x_interfaces_t interfaces = {ADAPTER_I2C_INTERFACES(&bus), .delay_ms = adapter_delay_ms};

    if (sht4x_init(&dev, &interfaces) != SHT4X_OK) {
        printf("chip not found\n");
        return;
    }
    if (sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_OK) {
        printf("%.2f C, %.1f %%RH\n", (double)data.temperature_c, (double)data.humidity_rh);
    }
}
```

## Dependencies

C99 only. No dynamic allocation, no global variables.

## Compatibility

The public structures change between versions. Read the notes of each version when updating.

## License and version

MIT (see `LICENSE`). The version is `SHT4X_VERSION_STRING`, in `include/sht4x.h`, and is the same as the tag of the
repository and as the one in `idf_component.yml`.
