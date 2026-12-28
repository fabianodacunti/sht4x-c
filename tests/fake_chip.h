/*******************************************************************************
 * @file   fake_chip.h
 * @brief  Fake chip and fake delay for the tests, with no hardware.
 *
 * The fake chip answers the bus function of the library as the SHT4x does (datasheet version 7.3): it takes one-byte
 * commands, answers a read with six bytes that carry their CRC, answers a NACK to a read while it is busy or when it
 * has nothing to say, and gives each answer only once. It refuses a transaction that writes and reads in the same
 * call, because the chip has no such transaction. The values below must match the macros of the library.
 *
 * @author Fabiano Bozzi D'Acunti
 * @copyright SPDX-License-Identifier: MIT
 ******************************************************************************/

#ifndef FAKE_CHIP_H
#define FAKE_CHIP_H

#ifdef __cplusplus
extern "C" {
#endif

/* *****************************************************************************
 * Includes
 ******************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sht4x.h"

/* *****************************************************************************
 * Public Macros
 ******************************************************************************/

/** @brief Command that measures with high precision. */
#define FAKE_CMD_MEASURE_HIGH (0xFDU)
/** @brief Command that reads the serial number. */
#define FAKE_CMD_SERIAL (0x89U)
/** @brief Command that resets the chip. */
#define FAKE_CMD_SOFT_RESET (0x94U)

/** @brief Number of bytes of an answer: two words, each with its CRC. */
#define FAKE_ANSWER_LENGTH (6U)

/** @brief Serial number the fake chip answers, as the library reports it. */
#define FAKE_SERIAL (0x12345678UL)
/** @brief Temperature that the fake result gives, in degrees Celsius: raw 0x6666. */
#define FAKE_EXPECTED_TEMPERATURE_C (25.0f)
/** @brief Humidity that the fake result gives, in %RH: raw 0x8000. */
#define FAKE_EXPECTED_HUMIDITY_RH (56.500954f)
/** @brief Tolerance of the values in the tests: well above the float rounding. */
#define FAKE_TOLERANCE (0.001f)

/* *****************************************************************************
 * Public Types
 ******************************************************************************/

/** @brief State of the fake chip; the tests change it to provoke each situation. */
typedef struct {
    uint8_t serial[FAKE_ANSWER_LENGTH]; /**< Answer to the serial number command: two words with their CRC. */
    uint8_t
        result[FAKE_ANSWER_LENGTH]; /**< Answer to the measure command: temperature word, CRC, humidity word, CRC. */
    uint32_t busy_reads;            /**< Reads answered with a NACK after a command, before the answer is ready. */
    uint32_t pending_busy;          /**< Reads still to be answered with a NACK. */
    uint8_t pending_command;        /**< Command whose answer waits to be read; zero when there is none. */
    uint8_t last_command;           /**< Last command received. */
    bool nack;                      /**< Answer a NACK to every transaction. */
    int fail_code;                  /**< When not SHT4X_BUS_OK, answer this code to every transaction. */
    uint32_t fail_after;            /**< When not zero, fail every transaction after this many have been seen. */
    uint32_t transactions;          /**< Number of transactions seen. */
    uint32_t resets;                /**< Number of reset commands received. */
} fake_chip_t;

/* *****************************************************************************
 * Public Functions
 ******************************************************************************/

/**
 * @brief Puts the fake chip in its power-on state: with a serial number and a result of 25.0 C and 56.5 %RH.
 * @param[out] chip Fake chip to initialize.
 */
void fake_chip_init(fake_chip_t *chip);

/**
 * @brief Interfaces of the library on top of a fake chip.
 * @param[in] chip Fake chip the bus function talks to.
 * @return The interfaces, ready for sht4x_init().
 */
sht4x_interfaces_t fake_chip_base_interfaces(fake_chip_t *chip);

/**
 * @brief I2C bus function with the contract of sht4x_transfer_fn, backed by a fake chip.
 * @param[in,out] context   Pointer to a fake_chip_t.
 * @param[in]     tx        Bytes to send; the command, one byte.
 * @param[in]     tx_length Number of bytes to send.
 * @param[out]    rx        Buffer for the bytes to read.
 * @param[in]     rx_length Number of bytes to read.
 * @return SHT4X_BUS_OK, SHT4X_BUS_ERR_NACK when the chip is busy or has nothing to say, SHT4X_BUS_ERR_ARG for a
 *         transaction the chip would not understand, or the error the test asked for.
 */
int fake_i2c_transfer(void *context, const uint8_t *tx, size_t tx_length, uint8_t *rx, size_t rx_length);

/**
 * @brief Calculates the CRC-8 of a word as the chip does: polynomial 0x31, initial value 0xFF.
 * @param[in] data Pointer to the two bytes of the word.
 * @return The checksum.
 */
uint8_t fake_crc8(const uint8_t *data);

/**
 * @brief Fake delay that only counts its calls.
 * @param[in] ms Time asked for; ignored.
 */
void fake_delay_ms(uint32_t ms);

/** @brief Sets the count of calls to fake_delay_ms() to zero. */
void fake_delay_reset(void);

/**
 * @brief Tells how many times fake_delay_ms() was called since the last reset.
 * @return Number of calls.
 */
uint32_t fake_delay_count(void);

#ifdef __cplusplus
}
#endif

#endif /* FAKE_CHIP_H */
