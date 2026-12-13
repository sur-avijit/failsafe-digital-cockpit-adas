/*
 * QNX SDP 8.0 platform adaptation for ST VL53L1X API.
 * ST core sources and original ST copyright/license notices are retained.
 * This file replaces ST's Windows/EWK evaluation-board comms implementation.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <sys/neutrino.h>
#include <unistd.h>
#include <devctl.h>
#include <hw/i2c.h>

#include "vl53l1_platform.h"

#define QNX_I2C_DEVICE "/dev/i2c1"
#define QNX_I2C_CHUNK 56U

typedef struct {
    i2c_sendrecv_t hdr;
    uint8_t data[QNX_I2C_CHUNK + 2U];
} qnx_i2c_message_t;

static int g_i2c_fd = -1;
static pthread_mutex_t g_qnx_i2c_bus_mutex = PTHREAD_MUTEX_INITIALIZER;

int VL53L1_QNX_I2C_Lock(void)
{
    struct timespec deadline;
    if (clock_gettime(CLOCK_REALTIME, &deadline) != 0) return errno;
    deadline.tv_nsec += 250L * 1000L * 1000L;
    if (deadline.tv_nsec >= 1000000000L) {
        deadline.tv_sec += 1;
        deadline.tv_nsec -= 1000000000L;
    }
    return pthread_mutex_timedlock(&g_qnx_i2c_bus_mutex, &deadline);
}

void VL53L1_QNX_I2C_Unlock(void)
{
    (void)pthread_mutex_unlock(&g_qnx_i2c_bus_mutex);
}

static VL53L1_Error qnx_i2c_xfer(VL53L1_Dev_t *pdev, uint16_t reg,
                                 const uint8_t *tx, uint32_t tx_len,
                                 uint8_t *rx, uint32_t rx_len)
{
    qnx_i2c_message_t msg;
    int rc;
    uint32_t payload_len;

    if (pdev == NULL || g_i2c_fd < 0 ||
        (tx_len != 0U && tx == NULL) || (rx_len != 0U && rx == NULL) ||
        tx_len > QNX_I2C_CHUNK || rx_len > QNX_I2C_CHUNK)
        return VL53L1_ERROR_CONTROL_INTERFACE;

    memset(&msg, 0, sizeof(msg));
    msg.hdr.slave.addr = pdev->i2c_slave_address;
    msg.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
    msg.hdr.send_len = 2U + tx_len;
    msg.hdr.recv_len = rx_len;
    msg.hdr.stop = 1;
    msg.data[0] = (uint8_t)(reg >> 8);
    msg.data[1] = (uint8_t)(reg & 0xffU);
    if (tx_len != 0U) memcpy(&msg.data[2], tx, tx_len);

    payload_len = (msg.hdr.send_len > rx_len) ? msg.hdr.send_len : rx_len;
    rc = VL53L1_QNX_I2C_Lock();
    if (rc != EOK) return VL53L1_ERROR_CONTROL_INTERFACE;
    {
        const uint64_t timeout_ns = 250ULL * 1000ULL * 1000ULL;
        if (TimerTimeout(CLOCK_MONOTONIC,
                         _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                         NULL, &timeout_ns, NULL) == -1) {
            rc = errno ? errno : EIO;
        } else {
            rc = devctl(g_i2c_fd, DCMD_I2C_SENDRECV, &msg,
                        (int)(sizeof(i2c_sendrecv_t) + payload_len), NULL);
        }
    }
    VL53L1_QNX_I2C_Unlock();
    if (rc != EOK) {
        if (rc == ETIMEDOUT) errno = ETIMEDOUT;
        return VL53L1_ERROR_CONTROL_INTERFACE;
    }
    if (rx_len != 0U) memcpy(rx, msg.data, rx_len);
    return VL53L1_ERROR_NONE;
}

VL53L1_Error VL53L1_CommsInitialise(VL53L1_Dev_t *pdev, uint8_t comms_type,
                                   uint16_t comms_speed_khz)
{
    (void)comms_speed_khz;
    if (pdev == NULL || comms_type != VL53L1_I2C)
        return VL53L1_ERROR_CONTROL_INTERFACE;
    if (g_i2c_fd >= 0) close(g_i2c_fd);
    g_i2c_fd = open(QNX_I2C_DEVICE, O_RDWR);
    return (g_i2c_fd >= 0) ? VL53L1_ERROR_NONE : VL53L1_ERROR_CONTROL_INTERFACE;
}

VL53L1_Error VL53L1_CommsClose(VL53L1_Dev_t *pdev)
{
    (void)pdev;
    if (g_i2c_fd >= 0) { close(g_i2c_fd); g_i2c_fd = -1; }
    return VL53L1_ERROR_NONE;
}

VL53L1_Error VL53L1_WriteMulti(VL53L1_Dev_t *pdev, uint16_t index,
                               uint8_t *pdata, uint32_t count)
{
    uint32_t off = 0;
    if (count != 0U && pdata == NULL) return VL53L1_ERROR_CONTROL_INTERFACE;
    while (off < count) {
        uint32_t n = count - off;
        if (n > QNX_I2C_CHUNK) n = QNX_I2C_CHUNK;
        VL53L1_Error e = qnx_i2c_xfer(pdev, (uint16_t)(index + off),
                                     pdata + off, n, NULL, 0U);
        if (e != VL53L1_ERROR_NONE) return e;
        off += n;
    }
    return VL53L1_ERROR_NONE;
}

VL53L1_Error VL53L1_ReadMulti(VL53L1_Dev_t *pdev, uint16_t index,
                              uint8_t *pdata, uint32_t count)
{
    uint32_t off = 0;
    if (count != 0U && pdata == NULL) return VL53L1_ERROR_CONTROL_INTERFACE;
    while (off < count) {
        uint32_t n = count - off;
        if (n > QNX_I2C_CHUNK) n = QNX_I2C_CHUNK;
        VL53L1_Error e = qnx_i2c_xfer(pdev, (uint16_t)(index + off),
                                     NULL, 0U, pdata + off, n);
        if (e != VL53L1_ERROR_NONE) return e;
        off += n;
    }
    return VL53L1_ERROR_NONE;
}

VL53L1_Error VL53L1_WrByte(VL53L1_Dev_t *p, uint16_t i, uint8_t d)
{ return VL53L1_WriteMulti(p, i, &d, 1U); }
VL53L1_Error VL53L1_WrWord(VL53L1_Dev_t *p, uint16_t i, uint16_t d)
{ uint8_t b[2]={(uint8_t)(d>>8),(uint8_t)d}; return VL53L1_WriteMulti(p,i,b,2U); }
VL53L1_Error VL53L1_WrDWord(VL53L1_Dev_t *p, uint16_t i, uint32_t d)
{ uint8_t b[4]={(uint8_t)(d>>24),(uint8_t)(d>>16),(uint8_t)(d>>8),(uint8_t)d}; return VL53L1_WriteMulti(p,i,b,4U); }
VL53L1_Error VL53L1_RdByte(VL53L1_Dev_t *p, uint16_t i, uint8_t *d)
{ return VL53L1_ReadMulti(p,i,d,1U); }
VL53L1_Error VL53L1_RdWord(VL53L1_Dev_t *p, uint16_t i, uint16_t *d)
{ uint8_t b[2]; VL53L1_Error e=VL53L1_ReadMulti(p,i,b,2U); if(e==VL53L1_ERROR_NONE)*d=(uint16_t)(((uint16_t)b[0]<<8)|b[1]); return e; }
VL53L1_Error VL53L1_RdDWord(VL53L1_Dev_t *p, uint16_t i, uint32_t *d)
{ uint8_t b[4]; VL53L1_Error e=VL53L1_ReadMulti(p,i,b,4U); if(e==VL53L1_ERROR_NONE)*d=((uint32_t)b[0]<<24)|((uint32_t)b[1]<<16)|((uint32_t)b[2]<<8)|b[3]; return e; }

static VL53L1_Error qnx_sleep_ns(uint64_t ns)
{
    struct timespec req, rem;
    req.tv_sec = (time_t)(ns / 1000000000ULL);
    req.tv_nsec = (long)(ns % 1000000000ULL);
    while (nanosleep(&req, &rem) == -1) {
        if (errno != EINTR) return VL53L1_ERROR_CONTROL_INTERFACE;
        req = rem;
    }
    return VL53L1_ERROR_NONE;
}
VL53L1_Error VL53L1_WaitUs(VL53L1_Dev_t *p, int32_t us)
{ (void)p; return (us < 0) ? VL53L1_ERROR_INVALID_PARAMS : qnx_sleep_ns((uint64_t)us*1000ULL); }
VL53L1_Error VL53L1_WaitMs(VL53L1_Dev_t *p, int32_t ms)
{ (void)p; return (ms < 0) ? VL53L1_ERROR_INVALID_PARAMS : qnx_sleep_ns((uint64_t)ms*1000000ULL); }

VL53L1_Error VL53L1_GetTimerFrequency(int32_t *hz)
{ if(!hz)return VL53L1_ERROR_INVALID_PARAMS; *hz=1000; return VL53L1_ERROR_NONE; }
VL53L1_Error VL53L1_GetTimerValue(int32_t *count)
{
    struct timespec ts; uint64_t ms;
    if(!count || clock_gettime(CLOCK_MONOTONIC,&ts)!=0) return VL53L1_ERROR_CONTROL_INTERFACE;
    ms=(uint64_t)ts.tv_sec*1000ULL+(uint64_t)ts.tv_nsec/1000000ULL;
    *count=(int32_t)(ms & 0x7fffffffU); return VL53L1_ERROR_NONE;
}
VL53L1_Error VL53L1_GetTickCount(VL53L1_Dev_t *pdev, uint32_t *ms)
{
    (void)pdev;
    struct timespec ts;
    if(!ms || clock_gettime(CLOCK_MONOTONIC,&ts)!=0) return VL53L1_ERROR_CONTROL_INTERFACE;
    *ms=(uint32_t)((uint64_t)ts.tv_sec*1000ULL+(uint64_t)ts.tv_nsec/1000000ULL);
    return VL53L1_ERROR_NONE;
}

VL53L1_Error VL53L1_GpioSetMode(uint8_t pin, uint8_t mode) { (void)pin;(void)mode; return VL53L1_ERROR_NONE; }
VL53L1_Error VL53L1_GpioSetValue(uint8_t pin, uint8_t value) { (void)pin;(void)value; return VL53L1_ERROR_NONE; }
VL53L1_Error VL53L1_GpioGetValue(uint8_t pin, uint8_t *value) { (void)pin; if(value)*value=0; return VL53L1_ERROR_NONE; }
VL53L1_Error VL53L1_GpioXshutdown(uint8_t value) { (void)value; return VL53L1_ERROR_NONE; }
VL53L1_Error VL53L1_GpioCommsSelect(uint8_t value) { (void)value; return VL53L1_ERROR_NONE; }
VL53L1_Error VL53L1_GpioPowerEnable(uint8_t value) { (void)value; return VL53L1_ERROR_NONE; }
VL53L1_Error VL53L1_GpioInterruptEnable(void (*function)(void), uint8_t edge_type) { (void)function;(void)edge_type; return VL53L1_ERROR_NONE; }
VL53L1_Error VL53L1_GpioInterruptDisable(void) { return VL53L1_ERROR_NONE; }
VL53L1_Error VL53L1_WaitValueMaskEx(VL53L1_Dev_t *p, uint32_t timeout_ms,
                                    uint16_t index, uint8_t value, uint8_t mask,
                                    uint32_t poll_delay_ms)
{
    uint32_t start=0, now=0; uint8_t v=0;
    if (VL53L1_GetTickCount(p, &start)!=VL53L1_ERROR_NONE) return VL53L1_ERROR_CONTROL_INTERFACE;
    for (;;) {
        VL53L1_Error e=VL53L1_RdByte(p,index,&v); if(e!=VL53L1_ERROR_NONE)return e;
        if ((v & mask)==value) return VL53L1_ERROR_NONE;
        if (VL53L1_GetTickCount(p, &now)!=VL53L1_ERROR_NONE) return VL53L1_ERROR_CONTROL_INTERFACE;
        if ((uint32_t)(now-start)>=timeout_ms) return VL53L1_ERROR_TIME_OUT;
        (void)VL53L1_WaitMs(p,(int32_t)(poll_delay_ms ? poll_delay_ms : 1U));
    }
}
