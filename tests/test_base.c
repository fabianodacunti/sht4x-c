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

/** @brief Life cycle: init, repeated init (also with the stored interfaces), read arguments and deinit. */
static void test_life_cycle(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);

    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);
    CHECK(dev.initialized);
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);

    /* The natural recovery call: the interfaces are the ones the instance already holds. */
    CHECK(sht4x_init(&dev, &dev.interfaces) == SHT4X_OK);
    CHECK(dev.initialized);

    CHECK(sht4x_deinit(&dev) == SHT4X_OK);
    CHECK(!dev.initialized);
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
    test_life_cycle();
    test_serial();
    test_info();
    test_names();
    return check_report("test_base");
}
