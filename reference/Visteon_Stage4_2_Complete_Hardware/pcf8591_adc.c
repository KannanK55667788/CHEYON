
#include "pcf8591_adc.h"

#include <stdio.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <devctl.h>
#include <hw/i2c.h>

/* Initialize I2C device */

int pcf8591_init(const char *dev_path)
{
    if (dev_path == NULL) {
        return -1;
    }

    int fd = open(dev_path, O_RDWR);

    if (fd < 0) {
        perror("Unable to open I2C device");
        return -1;
    }

    printf("I2C device opened: %s\n", dev_path);

    return fd;
}

/* Read selected ADC channel */

int pcf8591_read_channel(int fd,
                         uint8_t channel,
                         uint8_t *val)
{
    if (fd < 0 || channel > 3 || val == NULL) {
        return -1;
    }

    struct {
        i2c_sendrecv_t hdr;
        uint8_t buf[4];
    } i2c_cmd = {0};

    /* Single-ended mode.
       Auto-increment and DAC disabled. */

    uint8_t ctrl_byte = channel & 0x03;

    i2c_cmd.hdr.slave.addr = PCF8591_I2C_ADDR;
    i2c_cmd.hdr.slave.fmt = I2C_ADDRFMT_7BIT;

    i2c_cmd.hdr.send_len = 1;
    i2c_cmd.hdr.recv_len = 4;
    i2c_cmd.hdr.stop = 1;

    i2c_cmd.buf[0] = ctrl_byte;

    int ret = devctl(
        fd,
        DCMD_I2C_SENDRECV,
        &i2c_cmd,
        sizeof(i2c_sendrecv_t) + sizeof(i2c_cmd.buf),
        NULL
    );

    if (ret != EOK) {
        fprintf(stderr,
                "ADC channel %u failed: %s (%d)\n",
                (unsigned)channel,
                strerror(ret),
                ret);

        return -1;
    }

    /* Discard first two bytes.
       Average the remaining two samples. */

    *val = (uint8_t)(
        ((unsigned)i2c_cmd.buf[2] +
         (unsigned)i2c_cmd.buf[3] + 1) / 2
    );

    return 0;
}

/* Close I2C device */

void pcf8591_close(int fd)
{
    if (fd >= 0) {
        close(fd);
    }
}
