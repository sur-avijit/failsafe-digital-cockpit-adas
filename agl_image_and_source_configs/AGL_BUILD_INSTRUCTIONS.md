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

### 1. Source initialization

Use unagi as branch name and then run repo commands to get the sources on the host build machine.

### 2. Build environment setup

~/AGL/unagi$ source meta-agl/scripts/aglsetup.sh -m virtio-aarch64 -b build-virtio-aarch64_test agl-app-framework agl-demo agl-flutter agl-kuksa-val agl-pipewire agl-rdp agl-selinux agl-virt
 
### 3. Project-specific configuration

Configuration files that worked for my setup are shared here under <build_config_files> bblayers.conf, local.conf . 
### 4. Build AGL Image

bitbake flutter-ics-homescreen

## Digital Cockpit build and deployment steps

The configuration files provided in this directory contain the project-specific settings used to prepare the AGL guest image for deployment under QNX Hypervisor 8.0.

This part of document shows how the Flutter application source was brought into
the AGL Yocto development workspace, modified to implement the Digital Cockpit
dashboard, rebuilt with BitBak and configured for deployment on the AGL guest.

#### i) Enter the AGL build directory

Open a terminal on the Ubuntu build machine and change to the existing AGL
Yocto build directory:

    $ cd ~/AGL/unagi/build-virtio-aarch64

Run the remaining devtool and BitBake commands from this build environment.

#### ii) Check out the Flutter application and source using devtool

The application source does not appear in the workspace automatically. Use Yocto devtool to create the development workspace and extract the recipe's source into it:

    $ devtool modify flutter-ics-homescreen

This command prepares the source tree for development under:

    ~/AGL/unagi/build-virtio-aarch64/workspace/sources/flutter-ics-homescreen

Optional verification of the devtool workspace status:

    $ devtool status

The source directory used for the application changes is:

    ~/AGL/unagi/build-virtio-aarch64/workspace/sources/flutter-ics-homescreen

#### iii) Backup the original Flutter source

Change to the source directory:

    $ cd ~/AGL/unagi/build-virtio-aarch64/workspace/sources/flutter-ics-homescreen

Before replacing the original Dart application, back up the existing lib directory, pubspec.yaml.

#### iv) Replace the Application Dart source

Replace the contents of the application's lib directory with the Digital Cockpit / ADAS Dashboard Dart source files provided in <flutter_app_src/adas_digital_cockpit> . Also replace pubspec.yaml .

#### v) Configure rm_work to preserve the development workspace

The following entries were added to:

    ~/AGL/unagi/build-virtio-aarch64/conf/local.conf

    INHERIT += "rm_work"
    RM_WORK_EXCLUDE += "flutter-ics-homescreen"

This excludes the flutter-ics-homescreen recipe from rm_work cleanup so that
its intermediate work files are retained.

#### vi) Synchronizing Flutter dependencies and building the modified Flutter application

The AGL BitBake recipe builds the application using: flutter pub get --enforce-lockfile --offline

This requires `pubspec.lock` to match the dependencies resolved by the AGL-provided Flutter SDK. If `pubspec.yaml` is modified but the lockfile is not synchronized, the BitBake `do_compile` task may fail with: Unable to satisfy `pubspec.yaml` using `pubspec.lock`

To resolve this, regenerate the lockfile using the AGL Flutter SDK and the Pub cache used by the BitBake build.

**Step 1: Navigate to the application source directory**
  $ cd ~/AGL/unagi/build-virtio-aarch64/workspace/sources/flutter-ics-homescreen

**Step 2: Back up the existing lockfile**
  $ cp pubspec.lock pubspec.lock.backup

**Step 3: Configure the AGL Flutter SDK**
  $ export PATH="$HOME/AGL/unagi/build-virtio-aarch64/tmp/work/aarch64-agl-linux/flutter-ics-homescreen/git/recipe-sysroot-native/usr/share/flutter/sdk/bin:$PATH"

**Step 4: Use the BitBake Pub cache**

  $ export PUB_CACHE="$HOME/AGL/unagi/build-virtio-aarch64/tmp/work/aarch64-agl-linux/flutter-ics-homescreen/git/pub_cache"

**Step 5: Regenerate the dependency lockfile offline**

  $ flutter pub get --offline

This updates `pubspec.lock` using the packages available in the AGL build's Pub cache, without requiring an internet connection.
Keep the updated `pubspec.lock` alongside `pubspec.yaml` in the application source repository.

**Step 6: Build the application using BitBake**
Return to the AGL build directory and build the modified application:
 $ cd ~/AGL/unagi/build-virtio-aarch64
 $ bitbake flutter-ics-homescreen

**Important:** Do not remove `pubspec.lock`. Keep it synchronized with `pubspec.yaml` so that the AGL offline build using `--enforce-lockfile` can resolve dependencies consistently.

This rebuilds the Flutter application using the existing flutter-ics-homescreen BitBake recipe and the modified source in the devtool workspace.

Important distinction:
- BitBake recipe name: flutter-ics-homescreen
- Devtool source directory: workspace/sources/flutter-ics-homescreen
- Runtime systemd service used on the target: adas_digital_cockpit.service

The existing BitBake recipe is reused; a separate BitBake recipe was not created for the Digital Cockpit application.

#### vii) Deployment on the AGL guest

The target is the AGL ARM64 guest running under the QNX Hypervisor.

A dedicated systemd service is used for the Digital Cockpit: 
    adas_digital_cockpit.service , application binary path : /usr/share/flutter/adas_digital_cockpit/3.38.3/release/lib/libapp.so

Disable the original Flutter Homescreen service:

    $ systemctl disable flutter-ics-homescreen.service

Reload systemd configuration:

    $ systemctl daemon-reload

Enable the Digital Cockpit service:

    $ systemctl enable adas_digital_cockpit.service

Start the Digital Cockpit application:

    $ systemctl start adas_digital_cockpit.service

Check service status:

    $ systemctl status adas_digital_cockpit.service

View service logs:

    $ journalctl -u adas_digital_cockpit.service -b --no-pager

These target-side commands assume that the adas_digital_cockpit.service unit
and the application bundle have already been installed on the AGL guest.

#### viii) Verify the target service

Check the original service state:

    systemctl is-enabled flutter-ics-homescreen.service

Check the Digital Cockpit service state:

    systemctl is-enabled adas_digital_cockpit.service
    systemctl is-active adas_digital_cockpit.service

Inspect the service definition when documenting the final deployment:

    systemctl cat adas_digital_cockpit.service

Record the exact ExecStart command and any launcher-script path from this output. Do not substitute an assumed launcher command.

#### ix) Display / Remote viewing path

The dashboard is viewed through the established AGL guest display path:

    AGL Guest
        |
        v
    Flutter
        |
        v
    flutter-auto / Weston
        |
        v
    RDP
        |
        v
    Remmina
        |
        v
    Ubuntu Development Machine
    
    
## Python heartbeat Agent deployment

For installation and configuration of the Python Heartbeat Agent on the AGL guest, refer to [`agl_agent/README.md`](agl_agent/README.md).    
