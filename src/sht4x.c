/*******************************************************************************
 * @file   sht4x.c
 * @brief  Implementation of the sht4x library.
 *
 * Implementation notes only: written from the Sensirion SHT4x datasheet, version 7.3 (June 2026). The chip has no
 * registers: it takes one-byte commands and answers with 16-bit words, each followed by a CRC-8. Only the measurement
 * with high precision (command 0xFD), the soft reset (0x94) and the serial number (0x89) are used. While the chip is
 * busy it answers a NACK to the address of a read, and the data can be read only once: the library therefore sends
 * the command, waits, and tries to read until the chip answers or the attempts run out. The chip does not support
 * clock stretching.
 *
 * @author Fabiano Bozzi D'Acunti
 * @copyright SPDX-License-Identifier: MIT
 ******************************************************************************/

/* *****************************************************************************
 * Includes
 ******************************************************************************/
#include "sht4x.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* *****************************************************************************
 * Private Macros
 ******************************************************************************/

#ifndef SHT4X_POLL_MS
/**
 * @brief Interval between two attempts to read the answer, in ms.
 *
 * One attempt that finds the chip busy is a short transaction, so 1 ms keeps the wait close to the real duration of
 * the measurement (6.9 ms typical at high precision, datasheet table 5).
 */
#define SHT4X_POLL_MS (1U)
#endif

/** @brief Name of the library; no parentheses, so it can be joined to other strings. */
#define SHT4X_LIBRARY_NAME "sht4x"

/** @brief Name of the chip; no parentheses, so it can be joined to other strings. */
#define SHT4X_CHIP_NAME "SHT4x"

/** @brief Command that measures the temperature and the humidity with high precision (datasheet table 8). */
#define SHT4X_CMD_MEASURE_HIGH (0xFDU)

/** @brief Command that reads the serial number (datasheet 4.7). */
#define SHT4X_CMD_SERIAL (0x89U)

/** @brief Command that resets the chip (datasheet 4.8). */
#define SHT4X_CMD_SOFT_RESET (0x94U)

/** @brief Time the chip needs after the soft reset, in ms: at most 1 ms (datasheet table 5). */
#define SHT4X_RESET_WAIT_MS (1U)

/** @brief Attempts to read the serial number before giving up; the chip answers at once, so a few are plenty. */
#define SHT4X_SERIAL_ATTEMPTS (10U)

/** @brief Size of an answer: two 16-bit words, each followed by its CRC. */
#define SHT4X_ANSWER_LENGTH (6U)

/** @brief Size of a word and its CRC, in bytes. */
#define SHT4X_WORD_LENGTH (3U)

/** @brief Polynomial of the CRC-8 of the chip: x^8 + x^5 + x^4 + 1 (datasheet table 7). */
#define SHT4X_CRC_POLYNOMIAL (0x31U)

/** @brief Initial value of the CRC-8 of the chip. */
#define SHT4X_CRC_INIT (0xFFU)

/** @brief Number of values of a 16-bit signal minus one, the divisor of the conversion (datasheet 4.6). */
#define SHT4X_SIGNAL_MAX (65535.0f)

/* *****************************************************************************
 * Private Functions
 ******************************************************************************/

/**
 * @brief Translates the code of a bus function into a status.
 * @param[in] code Value returned by the bus function.
 * @return SHT4X_OK, SHT4X_ERR_NOT_FOUND for a NACK (the chip did not answer) or SHT4X_ERR_BUS.
 */
static sht4x_status_t bus_status(int code)
{
    if (code == SHT4X_BUS_OK) {
        return SHT4X_OK;
    }
    if (code == SHT4X_BUS_ERR_NACK) {
        return SHT4X_ERR_NOT_FOUND;
    }
    return SHT4X_ERR_BUS;
}

/**
 * @brief Calculates the CRC-8 of two bytes, as the chip does (datasheet 4.4).
 * @param[in] data Pointer to the two bytes of a word.
 * @return The checksum.
 */
static uint8_t crc8(const uint8_t *data)
{
    uint8_t crc = SHT4X_CRC_INIT;

    for (size_t i = 0U; i < 2U; ++i) {
        crc ^= data[i];
        for (uint32_t bit = 0U; bit < 8U; ++bit) {
            crc = ((crc & 0x80U) != 0U) ? (uint8_t)((crc << 1) ^ SHT4X_CRC_POLYNOMIAL) : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

/**
 * @brief Checks the CRC of both words of an answer.
 * @param[in] answer The six bytes of an answer.
 * @return true if both checksums match.
 */
static bool answer_valid(const uint8_t *answer)
{
    return (crc8(&answer[0]) == answer[2]) && (crc8(&answer[SHT4X_WORD_LENGTH]) == answer[SHT4X_WORD_LENGTH + 2U]);
}

/**
 * @brief Joins the two bytes of a word of an answer, most significant first.
 * @param[in] word Pointer to the first byte of the word.
 * @return The 16-bit value.
 */
static uint16_t word_value(const uint8_t *word)
{
    return (uint16_t)(((uint16_t)word[0] << 8) | (uint16_t)word[1]);
}

/**
 * @brief Sends one command to the chip.
 * @param[in] dev     Instance with the interfaces already copied.
 * @param[in] command Command byte.
 * @return SHT4X_OK, SHT4X_ERR_NOT_FOUND (NACK) or SHT4X_ERR_BUS.
 */
static sht4x_status_t send_command(const sht4x_t *dev, uint8_t command)
{
    return bus_status(dev->interfaces.i2c_transfer(dev->interfaces.context, &command, 1U, NULL, 0U));
}

/**
 * @brief Tries once to read an answer.
 * @param[in]  dev   Instance with the interfaces already copied.
 * @param[out] out   Receives the six bytes when ready is set to true.
 * @param[out] ready Set to false while the chip is busy (it answers a NACK to the read).
 * @return SHT4X_OK (also when the chip is busy) or SHT4X_ERR_BUS.
 */
static sht4x_status_t try_read(const sht4x_t *dev, uint8_t *out, bool *ready)
{
    int code = dev->interfaces.i2c_transfer(dev->interfaces.context, NULL, 0U, out, SHT4X_ANSWER_LENGTH);

    if (code == SHT4X_BUS_ERR_NACK) {
        *ready = false; /* Busy: the datasheet (4.1) says the chip answers a NACK while it measures. */
        return SHT4X_OK;
    }
    if (code != SHT4X_BUS_OK) {
        return SHT4X_ERR_BUS;
    }

    *ready = true;
    return SHT4X_OK;
}

/**
 * @brief Sends a command and reads its answer, trying until the chip is ready or the attempts run out.
 * @param[in]  dev      Instance with the interfaces already copied.
 * @param[in]  command  Command that produces an answer of six bytes.
 * @param[out] out      Receives the six bytes only when SHT4X_OK is returned.
 * @param[in]  attempts Number of attempts to read, each one after SHT4X_POLL_MS.
 * @return SHT4X_OK, SHT4X_ERR_NOT_FOUND (NACK to the command), SHT4X_ERR_BUS, SHT4X_ERR_CRC or SHT4X_ERR_TIMEOUT.
 * @note The wait counts attempts instead of reading a clock: the library needs no time source, only delay_ms.
 */
static sht4x_status_t exchange(const sht4x_t *dev, uint8_t command, uint8_t *out, uint32_t attempts)
{
    uint8_t answer[SHT4X_ANSWER_LENGTH] = {0};
    sht4x_status_t status = send_command(dev, command);

    if (status != SHT4X_OK) {
        return status;
    }

    for (uint32_t attempt = 0U; attempt < attempts; ++attempt) {
        bool ready = false;

        dev->interfaces.delay_ms(SHT4X_POLL_MS);
        status = try_read(dev, answer, &ready);
        if (status != SHT4X_OK) {
            return status; /* A bus failure ends the wait at once. */
        }
        if (ready) {
            /* The data can be read only once: a wrong CRC is an error, and the caller measures again. */
            if (!answer_valid(answer)) {
                return SHT4X_ERR_CRC;
            }
            memcpy(out, answer, sizeof(answer));
            return SHT4X_OK;
        }
    }
    return SHT4X_ERR_TIMEOUT;
}

/**
 * @brief Brings the chip to a known state and reads its serial number.
 * @param[in,out] dev Instance with the interfaces already copied.
 * @return SHT4X_OK, SHT4X_ERR_NOT_FOUND (NACK), SHT4X_ERR_BUS, SHT4X_ERR_CRC or SHT4X_ERR_TIMEOUT.
 */
static sht4x_status_t identify_chip(sht4x_t *dev)
{
    uint8_t answer[SHT4X_ANSWER_LENGTH] = {0};
    sht4x_status_t status = send_command(dev, SHT4X_CMD_SOFT_RESET);

    if (status != SHT4X_OK) {
        return status; /* A NACK here is "not found": nobody answers at this address. */
    }

    dev->interfaces.delay_ms(SHT4X_RESET_WAIT_MS);
    status = exchange(dev, SHT4X_CMD_SERIAL, answer, SHT4X_SERIAL_ATTEMPTS);
    if (status != SHT4X_OK) {
        return status;
    }

    /* The serial number is two words: the first one holds the upper 16 bits. */
    dev->chip_id = ((uint32_t)word_value(&answer[0]) << 16) | (uint32_t)word_value(&answer[SHT4X_WORD_LENGTH]);
    return SHT4X_OK;
}

/**
 * @brief Converts an answer of a measurement to the units of sht4x_data_t (datasheet 4.6).
 * @param[in]  answer The six bytes of the answer: temperature word, CRC, humidity word, CRC.
 * @param[out] out    Receives the temperature and the humidity.
 */
static void convert_answer(const uint8_t *answer, sht4x_data_t *out)
{
    float temperature = -45.0f + ((175.0f * (float)word_value(&answer[0])) / SHT4X_SIGNAL_MAX);
    float humidity = -6.0f + ((125.0f * (float)word_value(&answer[SHT4X_WORD_LENGTH])) / SHT4X_SIGNAL_MAX);

    /* The formula can give values outside of the physical range; the datasheet advises limiting the humidity. */
    if (humidity < 0.0f) {
        humidity = 0.0f;
    }
    if (humidity > 100.0f) {
        humidity = 100.0f;
    }

    out->temperature_c = temperature;
    out->humidity_rh = humidity;
}

/**
 * @brief Starts a measurement and tries to read the result until it arrives or the attempts run out.
 * @param[in]  dev      Initialized instance.
 * @param[out] out      Receives the result only when SHT4X_OK is returned.
 * @param[in]  attempts Number of attempts to read, each one after SHT4X_POLL_MS.
 * @return SHT4X_OK, SHT4X_ERR_NOT_FOUND (NACK to the command), SHT4X_ERR_BUS, SHT4X_ERR_CRC or SHT4X_ERR_TIMEOUT.
 */
static sht4x_status_t measure(const sht4x_t *dev, sht4x_data_t *out, uint32_t attempts)
{
    uint8_t answer[SHT4X_ANSWER_LENGTH] = {0};
    sht4x_status_t status = exchange(dev, SHT4X_CMD_MEASURE_HIGH, answer, attempts);

    if (status != SHT4X_OK) {
        return status;
    }

    convert_answer(answer, out);
    return SHT4X_OK;
}

/* *****************************************************************************
 * Public Functions
 ******************************************************************************/

sht4x_status_t sht4x_init(sht4x_t *dev, const sht4x_interfaces_t *interfaces)
{
    if (dev == NULL || interfaces == NULL || interfaces->delay_ms == NULL || interfaces->i2c_transfer == NULL) {
        return SHT4X_ERR_ARG;
    }

    /* Copy first: interfaces may point to the copy stored in dev, which the memset below would clear. */
    const sht4x_interfaces_t copy = *interfaces;

    /* Do not trust the previous content of the instance. */
    memset(dev, 0, sizeof(*dev));
    dev->interfaces = copy;

    sht4x_status_t status = identify_chip(dev);

    if (status != SHT4X_OK) {
        memset(dev, 0, sizeof(*dev)); /* The instance stays not initialized; calling init again is the recovery. */
        return status;
    }

    dev->initialized = true;
    return SHT4X_OK;
}

sht4x_status_t sht4x_deinit(sht4x_t *dev)
{
    if (dev == NULL) {
        return SHT4X_ERR_ARG;
    }

    /* The chip is idle between measurements, so there is nothing to put at rest. */
    memset(dev, 0, sizeof(*dev));
    return SHT4X_OK;
}

sht4x_status_t sht4x_read(sht4x_t *dev, sht4x_data_t *data, uint32_t timeout_ms)
{
    if (dev == NULL || data == NULL) {
        return SHT4X_ERR_ARG;
    }
    if (!dev->initialized) {
        return SHT4X_ERR_NOT_INIT;
    }

    /* The previous result stops counting as soon as a new read starts. */
    dev->data_valid = false;

    /* The timeout is the wait for the measurement, converted to a number of attempts. It rounds up, so the wait is
     * never shorter than asked. */
    uint32_t limit_ms = (timeout_ms == SHT4X_TIMEOUT_DEFAULT) ? SHT4X_TIMEOUT_DEFAULT_MS : timeout_ms;
    uint32_t attempts = limit_ms / SHT4X_POLL_MS;
    sht4x_data_t local = {0};

    if ((limit_ms % SHT4X_POLL_MS) != 0U) {
        ++attempts;
    }

    sht4x_status_t status = measure(dev, &local, attempts);

    if (status != SHT4X_OK) {
        return status;
    }

    /* All or nothing: the result is stored and returned only when the whole read worked. */
    dev->data = local;
    dev->data_valid = true;
    *data = local;
    return SHT4X_OK;
}

bool sht4x_has_valid_data(const sht4x_t *dev)
{
    /* True only for an initialized instance whose last read worked. */
    return (dev != NULL) && dev->initialized && dev->data_valid;
}

float sht4x_get_temperature_c(const sht4x_t *dev)
{
    /* NaN, and not zero, tells "no valid data" apart from a real reading. */
    return sht4x_has_valid_data(dev) ? dev->data.temperature_c : NAN;
}

float sht4x_get_humidity_rh(const sht4x_t *dev)
{
    /* NaN, and not zero, tells "no valid data" apart from a real reading. */
    return sht4x_has_valid_data(dev) ? dev->data.humidity_rh : NAN;
}

sht4x_status_t sht4x_get_info(const sht4x_t *dev, sht4x_info_t *info)
{
    if (dev == NULL || info == NULL) {
        return SHT4X_ERR_ARG;
    }

    /* The fixed part does not depend on the instance. */
    info->library_name = SHT4X_LIBRARY_NAME;
    info->library_version = SHT4X_VERSION_STRING;
    info->chip_name = SHT4X_CHIP_NAME;

    /* The part of the instance is zero until the init succeeded, so a failed init shows "not initialized". */
    info->initialized = dev->initialized;
    info->chip_id = dev->initialized ? dev->chip_id : 0U;
    return SHT4X_OK;
}

const char *sht4x_status_name(sht4x_status_t status)
{
    switch (status) {
    case SHT4X_OK:
        return "SHT4X_OK";
    case SHT4X_ERR_ARG:
        return "SHT4X_ERR_ARG";
    case SHT4X_ERR_NOT_INIT:
        return "SHT4X_ERR_NOT_INIT";
    case SHT4X_ERR_NOT_FOUND:
        return "SHT4X_ERR_NOT_FOUND";
    case SHT4X_ERR_BUS:
        return "SHT4X_ERR_BUS";
    case SHT4X_ERR_TIMEOUT:
        return "SHT4X_ERR_TIMEOUT";
    case SHT4X_ERR_CRC:
        return "SHT4X_ERR_CRC";
    default:
        return "SHT4X_UNKNOWN";
    }
}
