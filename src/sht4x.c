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

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* *****************************************************************************
 * Private Macros
 ******************************************************************************/

/** @brief Name of the library; no parentheses, so it can be joined to other strings. */
#define SHT4X_LIBRARY_NAME "sht4x"

/** @brief Name of the chip; no parentheses, so it can be joined to other strings. */
#define SHT4X_CHIP_NAME "SHT4x"

/** @brief Command that resets the chip (datasheet 4.8). */
#define SHT4X_CMD_SOFT_RESET (0x94U)

/** @brief Time the chip needs after the soft reset, in ms: at most 1 ms (datasheet table 5). */
#define SHT4X_RESET_WAIT_MS (1U)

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
 * @brief Brings the chip to a known state.
 * @param[in,out] dev Instance with the interfaces already copied.
 * @return SHT4X_OK, SHT4X_ERR_NOT_FOUND (NACK) or SHT4X_ERR_BUS.
 */
static sht4x_status_t identify_chip(sht4x_t *dev)
{
    sht4x_status_t status = send_command(dev, SHT4X_CMD_SOFT_RESET);

    if (status != SHT4X_OK) {
        return status; /* A NACK here is "not found": nobody answers at this address. */
    }

    dev->interfaces.delay_ms(SHT4X_RESET_WAIT_MS);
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
