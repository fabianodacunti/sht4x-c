/*******************************************************************************
 * @file   sht4x.h
 * @brief  Driver for the Sensirion SHT4x humidity and temperature sensors (SHT40, SHT41, SHT43, SHT45), on I2C.
 *
 * The library reads the temperature, in degrees Celsius, and the relative humidity, in %RH: each call to sht4x_read()
 * sends the command "measure with high precision", waits for the sensor and returns both values, converted with the
 * formulas of the datasheet and checked with the CRC of the sensor. The sensor has no registers: it takes commands and
 * answers with words that carry a CRC. The heater and the faster, less precise measurements are not used. The library
 * has no platform code: the bus transfer function and the delay come from the caller, through sht4x_interfaces_t.
 *
 * @note   Datasheet: Sensirion, Datasheet SHT4x, version 7.3 (June 2026), checked on 2026-11-30.
 * @note   One instance per chip. No dynamic memory. C99 only. I2C is not validated on hardware yet.
 *
 * @author Fabiano Bozzi D'Acunti
 * @copyright SPDX-License-Identifier: MIT
 ******************************************************************************/

#ifndef SHT4X_H
#define SHT4X_H

#ifdef __cplusplus
extern "C" {
#endif

/* *****************************************************************************
 * Includes
 ******************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* *****************************************************************************
 * Public Macros
 ******************************************************************************/

/** @brief Marks a function whose returned status must not be ignored (warning only on GCC and Clang). */
#if defined(__GNUC__)
#define SHT4X_NODISCARD __attribute__((warn_unused_result))
#else
#define SHT4X_NODISCARD
#endif

/** @brief Major version of the library; the version macros are equal to the repository tag. */
#define SHT4X_VERSION_MAJOR (0U)
/** @brief Minor version of the library. */
#define SHT4X_VERSION_MINOR (1U)
/** @brief Patch version of the library. */
#define SHT4X_VERSION_PATCH (0U)
/** @brief Version of the library as text; no parentheses, so it can be joined to other strings. */
#define SHT4X_VERSION_STRING "0.1.0"

/** @brief Value an injected bus function returns when every byte was transferred. */
#define SHT4X_BUS_OK (0)
/** @brief Value an injected bus function returns for an invalid argument. */
#define SHT4X_BUS_ERR_ARG (1)
/** @brief Value an injected bus function returns when the chip did not answer (NACK). */
#define SHT4X_BUS_ERR_NACK (2)
/** @brief Value an injected bus function returns when the bus timed out or was busy. */
#define SHT4X_BUS_ERR_TIMEOUT (3)
/** @brief Value an injected bus function returns for any other problem. */
#define SHT4X_BUS_ERR_OTHER (4)

/** @brief I2C address of the parts that are ordered with the default address, 7 bits (datasheet section 9). */
#define SHT4X_I2C_ADDR_DEFAULT (0x44U)
/** @brief I2C address of the parts that are ordered with the second address, 7 bits (datasheet section 9). */
#define SHT4X_I2C_ADDR_ALT1 (0x45U)
/** @brief I2C address of the parts that are ordered with the third address, 7 bits (datasheet section 9). */
#define SHT4X_I2C_ADDR_ALT2 (0x46U)
/** @brief Fastest I2C clock the chip accepts, in Hz: fast mode plus, 1 MHz (datasheet 4.1). */
#define SHT4X_I2C_MAX_HZ (1000000U)

/** @brief Pass as timeout_ms to sht4x_read() to use the default timeout of the library. */
#define SHT4X_TIMEOUT_DEFAULT (0U)
/** @brief Default timeout used when SHT4X_TIMEOUT_DEFAULT is passed, in ms: the longest measurement plus a margin. */
#define SHT4X_TIMEOUT_DEFAULT_MS (20U)

/* *****************************************************************************
 * Public Types
 ******************************************************************************/

/** @brief Result of a library operation. */
typedef enum {
    SHT4X_OK = 0,        /**< Operation completed. */
    SHT4X_ERR_ARG,       /**< Null pointer or value out of range. */
    SHT4X_ERR_NOT_INIT,  /**< Instance not initialized. */
    SHT4X_ERR_NOT_FOUND, /**< The chip did not answer a command (NACK). */
    SHT4X_ERR_BUS,       /**< Bus failure. */
    SHT4X_ERR_TIMEOUT,   /**< The serial number or the measurement was not ready in the given time. */
    SHT4X_ERR_CRC        /**< Checksum of an answer did not match. */
} sht4x_status_t;

/**
 * @brief Waits for the given time.
 * @param[in] ms Time to wait, in ms; the function waits at least this long.
 */
typedef void (*sht4x_delay_ms_fn)(uint32_t ms);

/**
 * @brief One transaction with the chip: either sends bytes or reads bytes (the SHT4x has no write-then-read).
 * @param[in]  context   Pointer given in sht4x_interfaces_t, passed back untouched.
 * @param[in]  tx        Bytes to send (may be NULL when tx_length is 0).
 * @param[in]  tx_length Number of bytes to send.
 * @param[out] rx        Buffer for the bytes to read (may be NULL when rx_length is 0).
 * @param[in]  rx_length Number of bytes to read.
 * @return SHT4X_BUS_OK only if every byte was transferred; otherwise a SHT4X_BUS_ERR_* value.
 * @note tx_length > 0 and rx_length == 0: write. tx_length == 0 and rx_length > 0: read. The library never asks
 *       for both in one call.
 */
typedef int (*sht4x_transfer_fn)(void *context, const uint8_t *tx, size_t tx_length, uint8_t *rx, size_t rx_length);

/** @brief Everything the library needs from the platform. */
typedef struct {
    sht4x_delay_ms_fn delay_ms;     /**< Waits for the given time; required. */
    void *context;                  /**< Passed back, untouched, to the bus function; may be NULL. */
    sht4x_transfer_fn i2c_transfer; /**< I2C transaction; required. */
} sht4x_interfaces_t;

/** @brief Result of one measurement. */
typedef struct {
    float temperature_c; /**< Temperature, in degrees Celsius; the chip measures from -40 to 125. */
    float humidity_rh;   /**< Relative humidity, in %RH, limited to 0 to 100. */
} sht4x_data_t;

/** @brief One instance of the library, for one chip. Zero it where it is declared: sht4x_t dev = {0}; */
typedef struct {
    sht4x_interfaces_t interfaces; /**< Copy of the platform functions. */
    bool initialized;              /**< True after a successful sht4x_init(); cleared by sht4x_deinit(). */
    uint32_t chip_id;              /**< Serial number read from the chip at init. */
    sht4x_data_t data;             /**< Result of the last read; meaningful only while data_valid is true. */
    bool data_valid;               /**< True when the last read succeeded; cleared when a new read starts. */
} sht4x_t;

/** @brief Facts about the library and the state of one instance. */
typedef struct {
    /* Fixed: always filled. */
    const char *library_name;    /**< Name of the library, for example "sht4x". */
    const char *library_version; /**< Version of the library, equal to the repository tag. */
    const char *chip_name;       /**< Name of the chip, for example "SHT4x". */
    /* Of the instance: valid only when initialized is true; zero otherwise. */
    bool initialized; /**< True after a successful sht4x_init(). */
    uint32_t chip_id; /**< Serial number read from the chip at init; unique for each chip. */
} sht4x_info_t;

/* *****************************************************************************
 * Public Functions
 ******************************************************************************/

/**
 * @brief Initializes an instance and identifies the chip. It may be called again at any time (recovery).
 * @param[out] dev        Instance to initialize. Must not be NULL.
 * @param[in]  interfaces Platform functions; copied. Must not be NULL and must have every required member. It may
 *                        point to the interfaces already stored in dev.
 * @return SHT4X_OK on success, SHT4X_ERR_ARG for a null or incomplete argument, SHT4X_ERR_NOT_FOUND when the chip does
 *         not answer, SHT4X_ERR_BUS for a bus failure, SHT4X_ERR_TIMEOUT when the serial number did not come,
 *         SHT4X_ERR_CRC when the serial number has a wrong checksum.
 * @note After a failure the instance stays not initialized. The init resets the chip (soft reset) and reads its serial
 *       number, which is also the proof that a chip of this family is there: the SHT4x has no identification register.
 */
SHT4X_NODISCARD sht4x_status_t sht4x_init(sht4x_t *dev, const sht4x_interfaces_t *interfaces);

/**
 * @brief Marks the instance as not initialized.
 * @param[in,out] dev Instance to release. Must not be NULL.
 * @return SHT4X_OK on success, SHT4X_ERR_ARG for a null instance.
 * @note The chip is not touched, because it is idle between measurements. The bus is not closed.
 */
SHT4X_NODISCARD sht4x_status_t sht4x_deinit(sht4x_t *dev);

/**
 * @brief Measures the temperature and the humidity with high precision and waits for the result.
 * @param[in,out] dev        Initialized instance. Must not be NULL.
 * @param[out]    data       Receives the result only when the whole read succeeded. Must not be NULL.
 * @param[in]     timeout_ms Limit of the wait for the measurement, in ms, or SHT4X_TIMEOUT_DEFAULT.
 * @return SHT4X_OK on success, SHT4X_ERR_ARG, SHT4X_ERR_NOT_INIT, SHT4X_ERR_NOT_FOUND (NACK to the command),
 *         SHT4X_ERR_BUS, SHT4X_ERR_CRC or SHT4X_ERR_TIMEOUT when the chip did not finish in time.
 * @note It blocks for up to timeout_ms. A failed read invalidates the stored result and leaves data untouched. The
 *       measurement takes 6.9 ms typical and 8.3 ms at most (datasheet table 5).
 */
SHT4X_NODISCARD sht4x_status_t sht4x_read(sht4x_t *dev, sht4x_data_t *data, uint32_t timeout_ms);

/**
 * @brief Tells whether the last sht4x_read() succeeded, so that the stored result is valid.
 * @param[in] dev Instance to ask.
 * @return true if the most recent sht4x_read() since sht4x_init() returned SHT4X_OK; false if it failed, if no read
 *         was done yet, or for a null or not initialized instance.
 */
bool sht4x_has_valid_data(const sht4x_t *dev);

/**
 * @brief Temperature of the last read, in degrees Celsius.
 * @param[in] dev Instance to ask.
 * @return The temperature, or NaN when sht4x_has_valid_data() is false. The age of the value is up to the
 *         application, which timestamps its reads.
 * @note Do not build with -ffast-math (NaN would stop working).
 */
float sht4x_get_temperature_c(const sht4x_t *dev);

/**
 * @brief Relative humidity of the last read, in %RH.
 * @param[in] dev Instance to ask.
 * @return The humidity from 0 to 100, or NaN when sht4x_has_valid_data() is false. The age of the value is up to the
 *         application, which timestamps its reads.
 * @note Do not build with -ffast-math (NaN would stop working).
 */
float sht4x_get_humidity_rh(const sht4x_t *dev);

/**
 * @brief Fills a structure with facts about the library and the state of the instance.
 * @param[in]  dev  Instance; it does not need to be initialized. Must not be NULL.
 * @param[out] info Receives the information. Must not be NULL.
 * @return SHT4X_OK or SHT4X_ERR_ARG.
 * @note The fixed part is always filled, so it works before sht4x_init() and after one that failed. The part of the
 *       instance is valid only when info->initialized is true. The strings are constants that live as long as the
 *       program. Nothing is printed: the caller prints.
 */
SHT4X_NODISCARD sht4x_status_t sht4x_get_info(const sht4x_t *dev, sht4x_info_t *info);

/**
 * @brief Name of a status as text, for logs.
 * @param[in] status Status to name.
 * @return A constant string; never NULL.
 */
const char *sht4x_status_name(sht4x_status_t status);

#ifdef __cplusplus
}
#endif

#endif /* SHT4X_H */
