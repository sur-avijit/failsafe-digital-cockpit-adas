# QNX Hypervisor Configuration and Deployment

This directory contains the QNX Hypervisor configuration files used by the **Failsafe Digital Cockpit & ADAS** project on Raspberry Pi 5B.

It covers:

- Updating the Raspberry Pi 5 BSP image build configuration.
- Building the QNX Hypervisor host image (`ifs-rpi5.bin`) on the QNX development machine.
- Copying the image to the SD card's FAT32 `BOOT` partition.
- Preparing and using the SD card's QNX6 partition for guest VM files and host-side application files.
- The guest VM configuration files used by the QNX Hypervisor host.

> **Important:** The QNX SDP 8.0 installation and Raspberry Pi 5 BSP must already be installed on the development machine. The paths below use `/QNX_SDP8.0` as an example. Replace it with the actual location of your QNX SDP 8.0 installation.

## Directory Structure

```text
qnx_hypervisor_configs/
├── README.md
├── build_configs/
│   └── QNX_SDP8.0/
│       └── bsp/
└── qvmconf/
    ├── agl_guest.qvmconf
    └── qnx8_arm64_guest.qvmconf
```

### Directories and files

| Path | Description |
|---|---|
| `build_configs/QNX_SDP8.0/bsp/` | Project BSP build-configuration files maintained with this repository. |
| `qvmconf/agl_guest.qvmconf` | QNX Hypervisor VM configuration for the AGL Digital Cockpit guest. |
| `qvmconf/qnx8_arm64_guest.qvmconf` | QNX Hypervisor VM configuration for the QNX ARM64 ADAS guest. |

The BSP itself is installed separately as part of QNX SDP 8.0. The build steps below operate on that installed BSP tree.

## 1. Build the QNX Hypervisor Host Image

Build the Raspberry Pi 5B QNX boot image from the existing QNX SDP 8.0 BSP build setup on the **Linux development machine**.

### 1.1 Locate the Raspberry Pi 5 BSP

The BSP used for this project is:

```text
BSP_raspberrypi-bcm2712-rpi5_be-800_SVN1024006_JBN381
```
# Initialise QNX SDP 8.0 environment
$ source /path/to/QNX_SDP8.0/qnxsdp-env.sh

# Navigate to Raspberry Pi 5 BSP directory
$ cd /path/to/QNX_SDP8.0/bsp/BSP_raspberrypi-bcm2712-rpi5_be-800_SVN1024006_JBN381

### 1.2 Update `rpi5.build`

Before building, update the Raspberry Pi 5 image build file:

```text
${BSP_DIR}/images/rpi5.build
```

Make the project-required changes in `rpi5.build`. This file is part of the BSP image setup and determines the contents and configuration of the generated IFS image.

### 1.3 Build the BSP and generate the IFS image

Run `make` from the BSP root directory:

```bash
cd "${BSP_DIR}"
make
```

The resulting Raspberry Pi 5 image is expected at:

```text
${BSP_DIR}/images/ifs-rpi5.bin
```

Check that the image was generated before copying it to the SD card:

```bash
ls -lh "${BSP_DIR}/images/ifs-rpi5.bin"
```

## 2. Prepare the SD Card on the Linux Development Machine

The Raspberry Pi 5B SD card used in this setup has two partitions:

- A FAT32 partition labelled `BOOT`, containing the Raspberry Pi boot files and `ifs-rpi5.bin`.
- A second partition used as QNX6 storage for guest VM files and other files used by the QNX Hypervisor host.

The following is the partition information observed on the Linux development machine. The device name `/dev/sda` and mount path are examples from this setup; they may be different on another machine.

```text
$ sudo lsblk -f /dev/sda
NAME   FSTYPE FSVER LABEL UUID         FSAVAIL FSUSE% MOUNTPOINTS
sda
|-sda1 vfat   FAT32 BOOT  412D-052E    140.6M    44% /media/<user>/BOOT
`-sda2
```

### 2.1 Copy the generated IFS image to the BOOT partition

Mount the SD card's `BOOT` partition if it is not already mounted. Then copy the newly generated image to the root of that partition, replacing the existing `ifs-rpi5.bin`:

```bash
cp "${BSP_DIR}/images/ifs-rpi5.bin" /media/<user>/BOOT/ifs-rpi5.bin
sync
```

Replace `/media/<user>/BOOT` with the actual mount point reported by your Linux machine. Verify that the file is present:

```bash
ls -lh /media/<user>/BOOT/ifs-rpi5.bin
```

The `BOOT` partition has the following top-level layout in the working setup:

```text
/BOOT
├── bcm2712-d-rpi-5-b.dtb
├── bcm2712-rpi-5-b.dtb
├── bcm2712d0-rpi-5-b.dtb
├── cmdline.txt
├── config.txt
├── ifs-rpi5.bin
├── network-config
├── overlays/
├── qnx_config.txt
└── user-data
```

Only replace `ifs-rpi5.bin` as part of this image-update procedure unless another boot-file change is specifically required. Safely unmount/eject the SD card from Linux before removing it from the development machine.

> **Device safety:** Confirm the SD card's device name and mount point with `lsblk` before copying or formatting anything. Device names such as `/dev/sda` are not fixed and may refer to a different disk on another system.

## 3. Mount the QNX6 Guest-Storage Partition on the QNX Hypervisor Host

The second SD card partition is used for persistent storage on the QNX Hypervisor host. In this project it is mounted at:

```text
/var/guests
```

During the initial setup, the QNX6 partition was mounted with:

```sh
mkdir -p /var/guests
mount -t qnx6 /dev/sd0t177 /var/guests
```

The partition device name shown above is from the initial setup. In a later running-system capture, the mount output showed `/dev/sd0t131` mounted at `/var/guests`:

```text
/dev/sd0t131 on /var/guests type qnx6
```

Therefore, do **not** assume that `/dev/sd0t177` or `/dev/sd0t131` will be the correct device node on every setup. Check the actual devices and current mount state on the QNX host before mounting:

```sh
ls -l /dev/sd*
mount
df -h
```

Identify the correct QNX6 partition for the SD card before running the mount command. The partition used for `/var/guests` must be the QNX6 data partition, not the FAT32 `BOOT` partition. Do not format the partition again during normal boot or deployment; formatting will erase its contents.

In the working system, the QNX host reported approximately 29 GB for `/var/guests`, with the partition mounted as QNX6 storage.

## 4. Guest VM and Host File Layout

Once the QNX Hypervisor host is running and the QNX6 partition is mounted at `/var/guests`, create the guest storage directories as required:

```sh
cd /var/guests
mkdir -p qnx8_arm64_vm
mkdir -p agl_rdp_arm64_vm
```

The working deployment uses the following layout under `/var/guests`:

```text
/var/guests
├── agl_rdp_arm64_vm/
├── bkup/
├── host_supervisor
├── i2c_sensor_test
├── qnx8_arm64_vm/
├── start_guest_vms.sh
├── supervisor_shmem.json
└── supervisor_tcp.json
```

The directories are used for the guest VM files. The host-side executable, test utility, launch script and Supervisor configuration files are also kept on this persistent partition in the working setup.

Transfer the corresponding guest image and supporting files into the appropriate guest directory. Place the Host Supervisor executable, launch scripts and JSON configuration files at the paths expected by the launch scripts and Supervisor configuration. The exact contents can vary with the guest images and the version being deployed.

## 5. Guest VM Configuration Files in This Repository

The repository contains two QVM configuration files:

```text
qnx_hypervisor_configs/qvmconf/
├── agl_guest.qvmconf
└── qnx8_arm64_guest.qvmconf
```

- `agl_guest.qvmconf` describes the AGL Digital Cockpit guest VM.
- `qnx8_arm64_guest.qvmconf` describes the QNX ARM64 ADAS guest VM.

Use the relevant `.qvmconf` file when launching its guest with QNX Hypervisor. Keep the paths to the guest images and other referenced resources consistent with their actual deployment locations on the QNX host.

## 6. Deployment Checklist

Before starting the guest VMs, verify the following:

- [ ] The correct Raspberry Pi 5 BSP is installed with QNX SDP 8.0 on the development machine.
- [ ] The required project changes have been made to `images/rpi5.build`.
- [ ] The BSP build completed and generated `images/ifs-rpi5.bin`.
- [ ] The updated `ifs-rpi5.bin` has been copied to the SD card's `BOOT` partition.
- [ ] The SD card has been safely unmounted/ejected from the Linux development machine.
- [ ] The Raspberry Pi 5B has booted the updated QNX Hypervisor host image.
- [ ] The QNX6 partition is mounted at `/var/guests`.
- [ ] The QNX and AGL guest files are present in their respective directories.
- [ ] The `.qvmconf` files and any referenced image/resource paths match the deployment layout.

## Notes

- This documentation describes the build and deployment flow used for the Raspberry Pi 5B setup in this project.
- The QNX SDP installation path, Linux SD-card device name, SD-card mount point and QNX partition device node are machine-specific. Verify them on the system being used.
- The `ifs-rpi5.bin` file is the QNX boot image copied to the FAT32 `BOOT` partition. Guest VM storage is kept separately on the QNX6 partition mounted at `/var/guests`.
- QNX SDP, QNX Hypervisor, BSP files, AGL components and other third-party software remain subject to their respective licences.
