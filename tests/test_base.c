/*******************************************************************************
 * @file   test_base.c
 * @brief  Checks of the library: arguments, life cycle, timeout, errors, CRC, conversion and results.
 *
 * It runs against the fake chip, so it needs no hardware.
 *
 * @author Fabiano Bozzi D'Acunti
 * @copyright SPDX-License-Identifier: MIT
 ******************************************************************************/

/* *****************************************************************************
 * Includes
 ******************************************************************************/
#include "sht4x.h"

#include <math.h>
#include <string.h>

#include "check.h"
#include "fake_chip.h"

/* *****************************************************************************
 * Private Functions
 ******************************************************************************/

/**
 * @brief Sets the answer of the fake chip to a measurement, with the right CRC.
 * @param[in,out] chip        Fake chip.
 * @param[in]     temperature Raw temperature word.
 * @param[in]     humidity    Raw humidity word.
 */
static void set_result(fake_chip_t *chip, uint16_t temperature, uint16_t humidity)
{
    chip->result[0] = (uint8_t)(temperature >> 8);
    chip->result[1] = (uint8_t)(temperature & 0xFFU);
    chip->result[2] = fake_crc8(&chip->result[0]);
    chip->result[3] = (uint8_t)(humidity >> 8);
    chip->result[4] = (uint8_t)(humidity & 0xFFU);
    chip->result[5] = fake_crc8(&chip->result[3]);
}

/** @brief Arguments of sht4x_init() and sht4x_deinit(). */
static void test_arguments(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_interfaces_t interfaces = {0};
    sht4x_interfaces_t without_delay = {0};
    sht4x_interfaces_t without_bus = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);
    without_delay = interfaces;
    without_delay.delay_ms = NULL;
    without_bus = interfaces;
    without_bus.i2c_transfer = NULL;

    CHECK(sht4x_init(NULL, &interfaces) == SHT4X_ERR_ARG);
    CHECK(sht4x_init(&dev, NULL) == SHT4X_ERR_ARG);
    CHECK(sht4x_init(&dev, &without_delay) == SHT4X_ERR_ARG);
    CHECK(sht4x_init(&dev, &without_bus) == SHT4X_ERR_ARG);
    CHECK(sht4x_deinit(NULL) == SHT4X_ERR_ARG);
}

/** @brief A zeroed instance is not initialized and has no data. */
static void test_not_initialized(void)
{
    sht4x_t dev = {0};
    sht4x_data_t data = {0};

    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_ERR_NOT_INIT);
    CHECK(!sht4x_has_valid_data(&dev));
    CHECK(!sht4x_has_valid_data(NULL));
    CHECK(isnan(sht4x_get_temperature_c(&dev)));
    CHECK(isnan(sht4x_get_humidity_rh(&dev)));
    CHECK(isnan(sht4x_get_temperature_c(NULL)));
    CHECK(isnan(sht4x_get_humidity_rh(NULL)));
}

/** @brief Life cycle: init, repeated init (also with the stored interfaces), read arguments and deinit. */
static void test_life_cycle(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_data_t data = {0};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);

    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);
    CHECK(dev.initialized);
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);

    /* The natural recovery call: the interfaces are the ones the instance already holds. */
    CHECK(sht4x_init(&dev, &dev.interfaces) == SHT4X_OK);
    CHECK(dev.initialized);

    CHECK(sht4x_read(&dev, NULL, SHT4X_TIMEOUT_DEFAULT) == SHT4X_ERR_ARG);
    CHECK(sht4x_read(NULL, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_ERR_ARG);
    CHECK(sht4x_deinit(&dev) == SHT4X_OK);
    CHECK(!dev.initialized);
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_ERR_NOT_INIT);
}

/** @brief The timeout is counted in attempts, and the default is used when asked. */
static void test_timeout(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_data_t data = {.temperature_c = 1.0f, .humidity_rh = 2.0f};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);

    /* A chip that never finishes: it answers a NACK to every read, and the wait ends by the timeout. */
    chip.busy_reads = 1000U;

    fake_delay_reset();
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_ERR_TIMEOUT);
    CHECK(fake_delay_count() == SHT4X_TIMEOUT_DEFAULT_MS);

    fake_delay_reset();
    CHECK(sht4x_read(&dev, &data, 5U) == SHT4X_ERR_TIMEOUT);
    CHECK(fake_delay_count() == 5U);

    /* A failed read leaves the output untouched and invalidates the stored result. */
    CHECK(data.temperature_c == 1.0f);
    CHECK(data.humidity_rh == 2.0f);
    CHECK(!sht4x_has_valid_data(&dev));
    CHECK(isnan(sht4x_get_temperature_c(&dev)));
    CHECK(isnan(sht4x_get_humidity_rh(&dev)));

    /* A failed read is not sticky: the next one, with the chip ready, works. */
    chip.busy_reads = 0U;
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_OK);
    CHECK(sht4x_has_valid_data(&dev));
}

/** @brief A good read delivers, stores and exposes the result, after the chip was busy for a while. */
static void test_read(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_data_t data = {0};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);

    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);
    chip.busy_reads = 3U;

    fake_delay_reset();
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_OK);
    CHECK(fake_delay_count() == 4U); /* Three attempts that found the chip busy, and one that read the answer. */
    CHECK(fabsf(data.temperature_c - FAKE_EXPECTED_TEMPERATURE_C) < FAKE_TOLERANCE);
    CHECK(fabsf(data.humidity_rh - FAKE_EXPECTED_HUMIDITY_RH) < FAKE_TOLERANCE);
    CHECK(sht4x_has_valid_data(&dev));
    CHECK(sht4x_get_temperature_c(&dev) == data.temperature_c);
    CHECK(sht4x_get_humidity_rh(&dev) == data.humidity_rh);
}

/** @brief The conversion follows the datasheet at the ends of the range, and only the humidity is limited. */
static void test_conversion(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_data_t data = {0};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);

    /* Signals of zero: the temperature is -45 C and the humidity formula gives -6 %RH, which is limited to 0. */
    set_result(&chip, 0x0000U, 0x0000U);
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_OK);
    CHECK(fabsf(data.temperature_c - (-45.0f)) < FAKE_TOLERANCE);
    CHECK(data.humidity_rh == 0.0f);

    /* Full-scale signals: 130 C, and the humidity formula gives 119 %RH, which is limited to 100. */
    set_result(&chip, 0xFFFFU, 0xFFFFU);
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_OK);
    CHECK(fabsf(data.temperature_c - 130.0f) < FAKE_TOLERANCE);
    CHECK(data.humidity_rh == 100.0f);
}

/** @brief A wrong CRC in either word is an error, leaves the output untouched, and is not sticky. */
static void test_crc(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_data_t data = {.temperature_c = 1.0f, .humidity_rh = 2.0f};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);

    chip.result[2] ^= 0x01U; /* The CRC of the temperature word. */
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_ERR_CRC);
    chip.result[2] ^= 0x01U;

    chip.result[5] ^= 0x80U; /* The CRC of the humidity word. */
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_ERR_CRC);
    chip.result[5] ^= 0x80U;

    chip.result[1] ^= 0x10U; /* A data byte that changed, with the CRC of the original. */
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_ERR_CRC);
    chip.result[1] ^= 0x10U;

    CHECK(data.temperature_c == 1.0f);
    CHECK(data.humidity_rh == 2.0f);
    CHECK(!sht4x_has_valid_data(&dev));

    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_OK);
    CHECK(fabsf(data.temperature_c - FAKE_EXPECTED_TEMPERATURE_C) < FAKE_TOLERANCE);
}

/** @brief The serial number is checked with the CRC (the vector of the datasheet: CRC of 0xBEEF is 0x92). */
static void test_serial(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_info_t info = {0};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);

    CHECK(fake_crc8((const uint8_t[]){0xBEU, 0xEFU}) == 0x92U);

    const uint8_t beef[FAKE_ANSWER_LENGTH] = {0xBEU, 0xEFU, 0x92U, 0xBEU, 0xEFU, 0x92U};

    memcpy(chip.serial, beef, sizeof(beef));
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);
    CHECK(dev.chip_id == 0xBEEFBEEFUL);

    /* A wrong CRC on the second word: the init fails, and the instance shows "not initialized". */
    chip.serial[5] = 0x00U;
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_ERR_CRC);
    CHECK(!dev.initialized);
    CHECK(sht4x_get_info(&dev, &info) == SHT4X_OK);
    CHECK(!info.initialized);
    CHECK(info.chip_id == 0U);
}

/** @brief Bus problems after the init: a NACK to the command is "not found", anything else is a bus error. */
static void test_bus_errors(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_data_t data = {.temperature_c = 1.0f, .humidity_rh = 2.0f};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);

    chip.nack = true;
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_ERR_NOT_FOUND);
    chip.nack = false;

    chip.fail_code = SHT4X_BUS_ERR_TIMEOUT;
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_ERR_BUS);
    chip.fail_code = SHT4X_BUS_OK;

    CHECK(data.temperature_c == 1.0f);
    CHECK(data.humidity_rh == 2.0f);
    CHECK(!sht4x_has_valid_data(&dev));
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_OK);
}

/** @brief The information works before the init, after a failed init and after a good one. */
static void test_info(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_info_t info = {0};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);

    CHECK(sht4x_get_info(NULL, &info) == SHT4X_ERR_ARG);
    CHECK(sht4x_get_info(&dev, NULL) == SHT4X_ERR_ARG);

    /* Before the init: the fixed part is there and the part of the instance is empty. */
    CHECK(sht4x_get_info(&dev, &info) == SHT4X_OK);
    CHECK(strcmp(info.library_version, SHT4X_VERSION_STRING) == 0);
    CHECK(strcmp(info.chip_name, "SHT4x") == 0);
    CHECK(!info.initialized);

    /* After a failed init: still empty. */
    chip.nack = true;
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_ERR_NOT_FOUND);
    CHECK(sht4x_get_info(&dev, &info) == SHT4X_OK);
    CHECK(!info.initialized);
    CHECK(info.chip_id == 0U);
    chip.nack = false;

    /* After the init, with the serial number read from the chip. */
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);
    CHECK(sht4x_get_info(&dev, &info) == SHT4X_OK);
    CHECK(info.initialized);
    CHECK(info.chip_id == FAKE_SERIAL);
}

/** @brief Every status has a name, and the version text can be joined to other strings. */
static void test_names(void)
{
    const char banner[] = "sht4x " SHT4X_VERSION_STRING;

    CHECK(sht4x_status_name(SHT4X_OK) != NULL);
    CHECK(sht4x_status_name(SHT4X_ERR_CRC) != NULL);
    CHECK(sht4x_status_name((sht4x_status_t)99) != NULL);
    CHECK(strlen(banner) > strlen("sht4x "));
}

/* *****************************************************************************
 * Public Functions
 ******************************************************************************/

int main(void)
{
    test_arguments();
    test_not_initialized();
    test_life_cycle();
    test_timeout();
    test_read();
    test_conversion();
    test_crc();
    test_serial();
    test_bus_errors();
    test_info();
    test_names();
    return check_report("test_base");
}
