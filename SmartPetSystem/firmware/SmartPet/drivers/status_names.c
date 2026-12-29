/*
 * Shared status code to text mapping.
 */

#include "smartpet_types.h"

const char *sp_hw_status_name(SpHwStatus status)
{
    switch (status) {
        case SP_HW_OK: return "OK";
        case SP_HW_ERR_I2C_INIT: return "I2C_INIT";
        case SP_HW_ERR_GPIO: return "GPIO";
        case SP_HW_ERR_SHT30_COMM: return "SHT30_COMM";
        case SP_HW_ERR_SHT30_CRC: return "SHT30_CRC";
        case SP_HW_ERR_SHT30_RANGE: return "SHT30_RANGE";
        case SP_HW_ERR_BH1750_COMM: return "BH1750_COMM";
        case SP_HW_ERR_BH1750_RANGE: return "BH1750_RANGE";
        case SP_HW_ERR_I2C_COMM: return "I2C_COMM";
        case SP_HW_ERR_INIT_SYNC: return "INIT_SYNC";
        default: return "UNKNOWN";
    }
}
