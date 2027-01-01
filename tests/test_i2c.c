/*******************************************************************************
 * @file   test_i2c.c
 * @brief  Checks of the I2C bus part: the commands, the framing and the errors of the bus, against the fake chip.
 *
 * @author Fabiano Bozzi D'Acunti
 * @copyright SPDX-License-Identifier: MIT
 ******************************************************************************/

/* *****************************************************************************
 * Includes
 ******************************************************************************/
#include "sht4x.h"

#include <math.h>

#include "check.h"
#include "fake_chip.h"

/* *****************************************************************************
 * Private Functions
 ******************************************************************************/

/** @brief The init tells an absent chip from a bus failure and from a wrong answer. */
static void test_init_errors(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);

    /* Nobody answers (NACK to the first command): not found. */
    chip.nack = true;
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_ERR_NOT_FOUND);
    CHECK(!dev.initialized);
    chip.nack = false;

    /* The bus fails in another way: bus error. */
    chip.fail_code = SHT4X_BUS_ERR_TIMEOUT;
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_ERR_BUS);
    chip.fail_code = SHT4X_BUS_OK;

    /* The chip takes the commands but never has the serial number ready: timeout. */
    chip.busy_reads = 1000U;
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_ERR_TIMEOUT);
    CHECK(!dev.initialized);
    chip.busy_reads = 0U;

    /* Repeating the init after the failures recovers the instance. */
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);
    CHECK(dev.chip_id == FAKE_SERIAL);
}

/**
 * @brief The framing: a command and its answer are separate calls (the fake refuses a call that does both), the init
 * resets the chip and reads the serial number, and a read sends the measure command.
 */
static void test_framing(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_data_t data = {0};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);

    fake_delay_reset();
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);
    CHECK(chip.resets == 1U);
    CHECK(chip.last_command == FAKE_CMD_SERIAL);
    CHECK(fake_delay_count() == 2U); /* The wait after the reset, and the one attempt that read the serial number. */

    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_OK);
    CHECK(chip.last_command == FAKE_CMD_MEASURE_HIGH);
    CHECK(fabsf(data.temperature_c - FAKE_EXPECTED_TEMPERATURE_C) < FAKE_TOLERANCE);

    /* The data can be read only once, so each read sends the command again. */
    chip.result[0] = 0x00U;
    chip.result[1] = 0x00U;
    chip.result[2] = fake_crc8(&chip.result[0]);
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_OK);
    CHECK(fabsf(data.temperature_c - (-45.0f)) < FAKE_TOLERANCE);
}

/** @brief A bus failure during the read gives a bus error and leaves the output intact (all or nothing). */
static void test_bus_failure(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_data_t data = {.temperature_c = 1.0f, .humidity_rh = 2.0f};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);

    /* A read makes two transactions: the command and the read of the answer. Fail the second. */
    chip.fail_after = chip.transactions + 1U;
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_ERR_BUS);
    CHECK(data.temperature_c == 1.0f);
    CHECK(data.humidity_rh == 2.0f);
    CHECK(!sht4x_has_valid_data(&dev));
    CHECK(isnan(sht4x_get_humidity_rh(&dev)));

    /* The next read, with the bus back, works: nothing is sticky. */
    chip.fail_after = 0U;
    CHECK(sht4x_read(&dev, &data, SHT4X_TIMEOUT_DEFAULT) == SHT4X_OK);
    CHECK(fabsf(data.humidity_rh - FAKE_EXPECTED_HUMIDITY_RH) < FAKE_TOLERANCE);
}

/* *****************************************************************************
 * Public Functions
 ******************************************************************************/

int main(void)
{
    test_init_errors();
    test_framing();
    test_bus_failure();
    return check_report("test_i2c");
}
