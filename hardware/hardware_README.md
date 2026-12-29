# Hardware References – Failsafe Digital Cockpit & ADAS

This directory collects hardware-related reference links for the **Failsafe Digital Cockpit & ADAS** prototype. The project uses a Raspberry Pi 5B (8 GB RAM) as the hardware platform, with external sensors and status LEDs connected to the board and accessed by the QNX ADAS guest through the QNX Hypervisor hardware configuration.

The links below point to official board and sensor documentation, datasheets and vendor software resources relevant to the hardware used in the prototype.

> **Link verification:** The external links in this document were opened and checked against their page or document titles on **15 December 2026**. Links that could not be verified have been omitted. External websites may change their URLs over time.

## 1. Hardware used in the project

| Component | Interface used | Role in the prototype | Reference documentation |
|---|---|---|---|
| Raspberry Pi 5B (8 GB RAM) | 40-pin GPIO header and board interfaces | Main embedded hardware platform running QNX Hypervisor | [Raspberry Pi computer hardware documentation](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html) · [Raspberry Pi 5 product brief (PDF)](https://pip-assets.raspberrypi.com/categories/892-raspberry-pi-5/documents/RP-008348-DS-10-raspberry-pi-5-product-brief.pdf?disposition=inline) |
| VL53L1X time-of-flight distance sensor | I²C | Distance measurement | [ST VL53L1X product page](https://www.st.com/en/imaging-and-photonics-solutions/vl53l1x.html) · [VL53L1X datasheet (PDF)](https://www.st.com/resource/en/datasheet/vl53l1x.pdf) · [STSW-IMG007 full API package](https://www.st.com/en/embedded-software/stsw-img007.html) · [UM2356 API user manual (PDF)](https://www.st.com/resource/en/user_manual/um2356-vl53l1x-api-user-manual-stmicroelectronics.pdf) |
| MPU-6050 IMU | I²C | 3-axis accelerometer and 3-axis gyroscope data | [TDK MPU-6050 product information](https://product.tdk.com/en/search/sensor/mortion-inertial/imu/info?part_no=MPU-6050) · [MPU-6000/MPU-6050 product specification (PDF)](https://product.tdk.com/system/files/dam/doc/product/sensor/mortion-inertial/imu/data_sheet/mpu-6000-datasheet1.pdf) |
| HC-SR04 ultrasonic ranging module | GPIO (Trigger/Echo) | Distance measurement | [HC-SR04 datasheet (PDF; ElecFreaks document hosted by SparkFun)](https://cdn.sparkfun.com/datasheets/Sensors/Proximity/HCSR04.pdf) |
| Green, red and blue status LEDs | GPIO | Visual ADAS status indication | [Raspberry Pi GPIO and computer hardware documentation](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html) |
| 4 Channel 3.3V-5V Bi-Directional Logic Level Converter | GPIO |  HC-SR04 ultrasonic ranging module | https://robocraze.com/products/4-channel-3-3v-5v-bi-directional-logic-level-converter?variant=40193192394905&country=IN&currency=INR&utm_medium=product_sync&utm_source=google&utm_content=sag_organic&utm_campaign=sag_organic&utm_source=googleads&utm_medium=ppc&utm_campaign=24427507117&utm_content=_&utm_term=&campaignid=24427507117&adgroupid=&campaign=24427507117&gad_source=1&gad_campaignid=24421828016&gclid=Cj0KCQiAi8PZBhDKARIsAMAwa60OF3ec3JJ-7pS_bm3pVT8V6TVkvn7LvC0vw0UU5lBAJlcFVzXnYxgaAl9LEALw_wcB |

> **Note:** Sensor breakout boards and HC-SR04 modules are available from different vendors and may not have identical circuitry. Check the documentation for the exact module fitted to your prototype, not only the sensor IC datasheet.

## 2. Raspberry Pi 5B hardware and GPIO references

The official Raspberry Pi computer hardware documentation describes the 40-pin header, physical pin numbering, GPIO identifiers, I²C signals, voltage levels and electrical precautions:

- [Raspberry Pi computer hardware – GPIO header and pin functions](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html)
- [Raspberry Pi 5 product brief (PDF)](https://pip-assets.raspberrypi.com/categories/892-raspberry-pi-5/documents/RP-008348-DS-10-raspberry-pi-5-product-brief.pdf?disposition=inline)
- [Raspberry Pi documentation – Computers](https://www.raspberrypi.com/documentation/computers/)

### Electrical compatibility and wiring precautions

- Raspberry Pi GPIO signals use **3.3 V logic** and are **not 5 V tolerant**. Never connect a 5 V signal directly to a Raspberry Pi GPIO input. Refer to the official [Raspberry Pi GPIO documentation](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html) before wiring external hardware.
- The HC-SR04 datasheet specifies a 5 V supply and a TTL Echo output. Check the exact module and ensure that its Echo signal is suitable for a 3.3 V GPIO input. Use an appropriate level-shifting or voltage-divider circuit where required.
- Check the voltage requirements and onboard regulator/level-shifter circuitry of the specific VL53L1X and MPU-6050 breakout boards. Do not assume that all breakout boards have the same electrical design.
- Use suitable current-limiting resistors with the status LEDs. Confirm the LED polarity and rated current before connecting them to GPIO pins.
- Ensure that connected devices share a suitable common ground, unless the interface is intentionally isolated.

## 3. Sensor-specific documentation

### VL53L1X – Time-of-Flight distance sensor

- [ST VL53L1X product page](https://www.st.com/en/imaging-and-photonics-solutions/vl53l1x.html) – product information and links to ST documentation.
- [VL53L1X datasheet (PDF)](https://www.st.com/resource/en/datasheet/vl53l1x.pdf) – device characteristics, electrical information and interface details.
- [STSW-IMG007](https://www.st.com/en/embedded-software/stsw-img007.html) – ST's VL53L1X full API source package and documentation. The project uses this package as the upstream source for the QNX API integration.
- [UM2356 – VL53L1X API user manual (PDF)](https://www.st.com/resource/en/user_manual/um2356-vl53l1x-api-user-manual-stmicroelectronics.pdf) – describes the API functions and ranging sequence.

The project-specific QNX platform adapter is maintained in:

```text
../adas_qnx_server/platform/vl53l1_platform_qnx.c
```

The setup procedure for importing and adapting the ST API is documented in:

```text
../adas_qnx_server/README.md
../adas_qnx_server/setup.sh
```

### MPU-6050 – 6-axis IMU

- [TDK InvenSense MPU-6050 product information](https://product.tdk.com/en/search/sensor/mortion-inertial/imu/info?part_no=MPU-6050) – product characteristics and current product status.
- [MPU-6000/MPU-6050 product specification (PDF)](https://product.tdk.com/system/files/dam/doc/product/sensor/mortion-inertial/imu/data_sheet/mpu-6000-datasheet1.pdf) – electrical and functional specifications.

**Availability note:** TDK currently lists the MPU-6050 as **obsolete**. The documentation remains useful for existing modules, but check the exact breakout-board implementation and sourcing details when reproducing the hardware.

### HC-SR04 – Ultrasonic ranging module

- [HC-SR04 datasheet (PDF; ElecFreaks document hosted by SparkFun)](https://cdn.sparkfun.com/datasheets/Sensors/Proximity/HCSR04.pdf) – module connections, operating voltage and ranging timing information.

The HC-SR04 is a module-level reference rather than a single consistently controlled semiconductor product. Electrical details can differ between manufacturers and board revisions. Verify the supply and Echo output levels on the actual module before connecting it to the Raspberry Pi.

## 4. Project-specific hardware documentation

The external references above describe the board and sensor components. The following project files describe how the hardware is used in this implementation. Paths are relative to this `hardware/` directory:

| Project file or directory | Description |
|---|---|
| `../qnx_hypervisor_configs/README.md` | QNX Hypervisor BSP build, boot image preparation and guest configuration overview. |
| `../qnx_hypervisor_configs/qvmconf/` | QNX and AGL guest VM configuration files. |
| `../adas_qnx_server/README.md` | ADAS server setup, sensor integration and build instructions. |
| `../adas_qnx_server/setup_i2c_port.sh` | Project I²C port setup helper. |
| `../adas_qnx_server/app/src/` | Sensor acquisition and processing implementation. |
| `../adas_qnx_server/platform/vl53l1_platform_qnx.c` | QNX-specific VL53L1X platform adapter. |

For reproducibility, add the actual Raspberry Pi 5B physical pin numbers, GPIO identifiers, I²C bus/device details, power connections and any level-shifting components used by the prototype to a project wiring diagram or pin-mapping document. Do not infer these values from a generic pinout diagram.

