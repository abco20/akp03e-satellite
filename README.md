# AKP03E ESP32-S3 Companion Satellite

Firmware that connects an Ajazz AKP03E to an ESP32-S3 over USB and exposes it
as a Bitfocus Companion Advanced Satellite Surface over Wi-Fi.

This is an unofficial community project and is not affiliated with or endorsed
by Ajazz or Bitfocus.

## Usage

Install [ESP-IDF v5.5.4](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/get-started/)
and [mise](https://mise.jdx.dev/), then run:

```sh
mise install
mise run menuconfig
mise run build
mise run flash-monitor -- -p /dev/ttyUSB0
```

`menuconfig` contains only build-time device and hardware options; network
credentials are not compiled into the firmware.

On first boot, configure the device through the external USB-UART serial
console used for flashing and logs:

```text
wifi set "YOUR SSID" "YOUR PASSWORD"
companion set 192.168.1.10 16622
```

The device stores the settings in NVS and restarts automatically after both
commands have been entered. The firmware contains no fallback Wi-Fi or
Companion connection settings. Use `config show` to inspect the saved settings
(the password is never displayed), or `config reset` to erase them.

Connect the AKP03E to the ESP32-S3 USB host pins with a shared ground and a
stable external 5 V VBUS supply. The surface registers automatically when the
firmware connects to Companion.

## License

MIT

## LAN diagnostics and OTA

On a trusted LAN, open `http://<device-ip>/` for a snapshot of recent startup
events, USB and Companion state, and image counters. Refresh to update. This
read-only page is unauthenticated. The station broadcasts `AKP03E Satellite`
to UDP port 41622 on IP acquisition. The sender address is the device IP.

The two-slot 4 MB partition table requires an initial full serial flash.
The NVS location is unchanged. Before building, generate a unique signing key
once per installation if you want OTA. Keep the existing key for later builds.

```sh
test ! -e ota.key && openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out ota.key
openssl pkey -in ota.key -pubout -out main/ota_public.pem
```

Back up the private key securely. Both files are ignored by Git. Reconfigure
after changing the public key. Without the public key the OTA routes are
disabled. For subsequent application updates with the same partition layout,
build with the same public key and run:

```sh
python3 tools/ota.py <device-ip> build/akp03e_satellite.bin
```

The client signs a one-time challenge and the application digest. HTTP traffic
is unencrypted. Check the status page after the restart. Keep serial access
available for recovery as automatic rollback is not enabled.
