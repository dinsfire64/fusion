#include "mode.h"

#include <fx2i2c.h>

#define MODE_EEPROM_CHIP 0x51
#define MODE_EEPROM_ADDR 0x1ff0u // Reserved in an 8 KiB boot EEPROM.
#define MODE_MAGIC 0xa7
#define EEPROM_WRITE_POLL_LIMIT 166u

static bool read_mode_record(uint8_t *record)
{
    uint8_t address[2] = {MODE_EEPROM_ADDR >> 8, MODE_EEPROM_ADDR & 0xff};
    bool read_ok = false;
    if (i2c_start((uint8_t)(MODE_EEPROM_CHIP << 1)) && i2c_write(address, 2) &&
        i2c_start((uint8_t)((MODE_EEPROM_CHIP << 1) | 1)))
    {
        read_ok = i2c_read(record, 3);
    }
    if (!read_ok)
    {
        i2c_stop();
    }
    return read_ok;
}

static bool write_mode_record(uint8_t *record)
{
    uint8_t bytes[5] = {MODE_EEPROM_ADDR >> 8, MODE_EEPROM_ADDR & 0xff, record[0], record[1], record[2]};
    uint8_t attempt;
    if (!i2c_start((uint8_t)(MODE_EEPROM_CHIP << 1)) || !i2c_write(bytes, 5))
    {
        i2c_stop();
        return false;
    }
    i2c_stop();
    for (attempt = 0; attempt < EEPROM_WRITE_POLL_LIMIT; attempt++)
    {
        if (i2c_start((uint8_t)(MODE_EEPROM_CHIP << 1)))
        {
            i2c_stop();
            return true;
        }
    }
    i2c_stop();
    return false;
}

// The marker and complement reject blank or partially written records.
uint8_t mode_load(void)
{
    uint8_t record[3];
    if (read_mode_record(record) && record[0] == MODE_MAGIC && record[1] < MODE_COUNT &&
        record[2] == (uint8_t)~record[1])
    {
        return record[1];
    }
    return MODE_PIUIO;
}

void mode_save(uint8_t mode)
{
    uint8_t record[3];
    record[0] = MODE_MAGIC;
    record[1] = mode;
    record[2] = (uint8_t)~mode;
    write_mode_record(record);
}
