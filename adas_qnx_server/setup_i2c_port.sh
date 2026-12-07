#!/bin/sh

echo "Configure GPIO2 as alternate function 3 (I2C1) pull up mode"
gpio-rp1 set 2 a3 pu

echo "Configure GPIO3 as alternate function 3 (I2C1) pull up mode"
gpio-rp1 set 3 a3 pu

#I2C start
i2c-dwc-rpi5 -p0x1f00074000 -c200000000 -q39 --u1

#
isendrecv -n /dev/i2c1 -a 0x68 -l 1 0x75

isendrecv -n /dev/i2c1 -a 0x29 -l 1 0x01 0x0F
