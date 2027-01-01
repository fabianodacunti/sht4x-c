/*******************************************************************************
 * @file   test_poll.c
 * @brief  Check that the timeout is rounded up to a whole number of checks.
 *
 * It must be compiled with a poll interval above 1 ms, for example -DSHT4X_POLL_MS=5U, because with 1 ms every
 * timeout is already a whole number of checks.
 *
 * @author Fabiano Bozzi D'Acunti
 * @copyright SPDX-License-Identifier: MIT
 ******************************************************************************/

/* *****************************************************************************
 * Includes
 ******************************************************************************/
#include "sht4x.h"

#include "check.h"
#include "fake_chip.h"

/* *****************************************************************************
 * Private Macros
 ******************************************************************************/

#ifndef SHT4X_POLL_MS
#error "test_poll.c needs a poll interval above 1 ms: compile with -DSHT4X_POLL_MS=5U"
#endif

/* *****************************************************************************
 * Private Functions
 ******************************************************************************/

/**
 * @brief Counts the checks a read makes when the chip never gets ready.
 * @param[in] timeout_ms Timeout given to sht4x_read().
 * @return Number of calls to the delay function.
 */
static uint32_t checks_for(uint32_t timeout_ms)
{
    fake_chip_t chip = {0};
    sht4x_t dev = {0};
    sht4x_data_t data = {0};
    sht4x_interfaces_t interfaces = {0};

    fake_chip_init(&chip);
    interfaces = fake_chip_base_interfaces(&chip);
    CHECK(sht4x_init(&dev, &interfaces) == SHT4X_OK);

    chip.busy_reads = 1000000U;
    fake_delay_reset();
    CHECK(sht4x_read(&dev, &data, timeout_ms) == SHT4X_ERR_TIMEOUT);
    return fake_delay_count();
}

/* *****************************************************************************
 * Public Functions
 ******************************************************************************/

int main(void)
{
    /* The wait is never shorter than asked: a partial interval counts as a whole one. */
    CHECK(checks_for(1U) == 1U);
    CHECK(checks_for(SHT4X_POLL_MS) == 1U);
    CHECK(checks_for(SHT4X_POLL_MS + 1U) == 2U);
    CHECK(checks_for(7U) == (7U + SHT4X_POLL_MS - 1U) / SHT4X_POLL_MS);
    CHECK(checks_for(SHT4X_TIMEOUT_DEFAULT) == 1U + (SHT4X_TIMEOUT_DEFAULT_MS - 1U) / SHT4X_POLL_MS);
    return check_report("test_poll");
}
