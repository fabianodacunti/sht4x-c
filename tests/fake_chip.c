/*******************************************************************************
 * @file   fake_chip.c
 * @brief  Implementation of the fake chip and the fake delay.
 *
 * @author Fabiano Bozzi D'Acunti
 * @copyright SPDX-License-Identifier: MIT
 ******************************************************************************/

/* *****************************************************************************
 * Includes
 ******************************************************************************/
#include "fake_chip.h"

#include <string.h>

/* *****************************************************************************
 * Private Variables
 ******************************************************************************/

/** @brief Number of calls to fake_delay_ms() since the last reset. */
static uint32_t delay_calls = 0U;

/* *****************************************************************************
 * Private Functions
 ******************************************************************************/

/**
 * @brief Fills the answer of a command, as bytes with their CRC.
 * @param[out] answer Six bytes: first word, CRC, second word, CRC.
 * @param[in]  first  Value of the first word.
 * @param[in]  second Value of the second word.
 */
static void make_answer(uint8_t *answer, uint16_t first, uint16_t second)
{
    answer[0] = (uint8_t)(first >> 8);
    answer[1] = (uint8_t)(first & 0xFFU);
    answer[2] = fake_crc8(&answer[0]);
    answer[3] = (uint8_t)(second >> 8);
    answer[4] = (uint8_t)(second & 0xFFU);
    answer[5] = fake_crc8(&answer[3]);
}

/* *****************************************************************************
 * Public Functions
 ******************************************************************************/

uint8_t fake_crc8(const uint8_t *data)
{
    uint8_t crc = 0xFFU;

    for (size_t i = 0U; i < 2U; ++i) {
        crc ^= data[i];
        for (uint32_t bit = 0U; bit < 8U; ++bit) {
            crc = ((crc & 0x80U) != 0U) ? (uint8_t)((crc << 1) ^ 0x31U) : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

void fake_chip_init(fake_chip_t *chip)
{
    memset(chip, 0, sizeof(*chip));
    chip->fail_code = SHT4X_BUS_OK;

    /* Serial number 0x12345678, and a measurement of raw 0x6666 (25.0 C) and raw 0x8000 (56.5 %RH). */
    make_answer(chip->serial, 0x1234U, 0x5678U);
    make_answer(chip->result, 0x6666U, 0x8000U);
}

sht4x_interfaces_t fake_chip_base_interfaces(fake_chip_t *chip)
{
    sht4x_interfaces_t interfaces = {.delay_ms = fake_delay_ms, .context = chip, .i2c_transfer = fake_i2c_transfer};

    return interfaces;
}

int fake_i2c_transfer(void *context, const uint8_t *tx, size_t tx_length, uint8_t *rx, size_t rx_length)
{
    fake_chip_t *chip = (fake_chip_t *)context;

    /* The chip has no write-then-read: a call that does both is refused, so a library that tried it would fail. */
    if ((tx_length > 0U) == (rx_length > 0U)) {
        return SHT4X_BUS_ERR_ARG;
    }

    ++chip->transactions;

    if (chip->nack) {
        return SHT4X_BUS_ERR_NACK;
    }
    if (chip->fail_code != SHT4X_BUS_OK) {
        return chip->fail_code;
    }
    if (chip->fail_after != 0U && chip->transactions > chip->fail_after) {
        return SHT4X_BUS_ERR_OTHER;
    }

    if (tx_length > 0U) {
        /* A command: one byte. */
        if (tx_length != 1U) {
            return SHT4X_BUS_ERR_ARG;
        }
        chip->last_command = tx[0];
        chip->pending_command = 0U;
        if (tx[0] == FAKE_CMD_SOFT_RESET) {
            ++chip->resets;
        } else if (tx[0] == FAKE_CMD_MEASURE_HIGH || tx[0] == FAKE_CMD_SERIAL) {
            chip->pending_command = tx[0];
            chip->pending_busy = chip->busy_reads;
        } else {
            return SHT4X_BUS_ERR_ARG;
        }
        return SHT4X_BUS_OK;
    }

    /* A read: the answer, when the chip has one and is not busy; otherwise a NACK to the address. */
    if (rx_length != FAKE_ANSWER_LENGTH) {
        return SHT4X_BUS_ERR_ARG;
    }
    if (chip->pending_command == 0U) {
        return SHT4X_BUS_ERR_NACK;
    }
    if (chip->pending_busy > 0U) {
        --chip->pending_busy;
        return SHT4X_BUS_ERR_NACK;
    }

    memcpy(rx, (chip->pending_command == FAKE_CMD_SERIAL) ? chip->serial : chip->result, FAKE_ANSWER_LENGTH);
    chip->pending_command = 0U; /* The data can be read only once. */
    return SHT4X_BUS_OK;
}

void fake_delay_ms(uint32_t ms)
{
    (void)ms;
    ++delay_calls;
}

void fake_delay_reset(void)
{
    delay_calls = 0U;
}

uint32_t fake_delay_count(void)
{
    return delay_calls;
}
