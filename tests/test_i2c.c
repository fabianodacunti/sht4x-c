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

    /* Repeating the init after the failures recovers the instance. */
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);
}

/** @brief The framing: the init resets the chip (a command is a call that only writes). */
static void test_framing(void)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);

    fake_delay_reset();
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);
    CHECK(chip.resets == 1U);
    CHECK(chip.last_command == FAKE_CMD_SOFT_RESET);
    CHECK(fake_delay_count() == 1U); /* The wait after the reset. */
}

/* *****************************************************************************
 * Public Functions
 ******************************************************************************/

int main(void)
{
    test_init_errors();
    test_framing();
    return check_report("test_i2c");
}
