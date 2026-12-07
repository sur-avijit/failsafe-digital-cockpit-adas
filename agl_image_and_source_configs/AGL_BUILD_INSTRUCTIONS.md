# AGL Unagi – Build Instructions

This document contains the project-specific commands and configuration details used to build the AGL Unagi ARM64 image for the Digital Cockpit guest running under QNX Hypervisor 8.0.

## Official Documentation

Follow the official AGL Unagi build instructions:

[AGL Unagi – Building an AGL Image](https://docs.automotivelinux.org/en/unagi/#01_Getting_Started/02_Building_AGL_Image/02_Preparing_Your_Build_Host/)

## Project Build Environment

- Host OS: Ubuntu 22.04 LTS 
- AGL Release: Unagi
- Target Architecture: ARM64
- Target Machine: virtio-aarch64

## Build Commands

### 1. Source Initialization

Use unagi as branch name and then run repo commands to get the sources on the host build machine.

### 2. Build Environment Setup

~/AGL/unagi$ source meta-agl/scripts/aglsetup.sh -m virtio-aarch64 -b build-virtio-aarch64_test agl-app-framework agl-demo agl-flutter agl-kuksa-val agl-pipewire agl-rdp agl-selinux agl-virt
 
### 3. Project-Specific Configuration

Configuration files that worked for my setup are shared here under <build_config_files> bblayers.conf, local.conf . 
### 4. Build AGL Image

bitbake flutter-ics-homescreen

## Notes

The configuration files provided in this directory contain the project-specific settings used to prepare the AGL guest image for deployment under QNX Hypervisor 8.0.
