# ESPHome JRD-4035 UHF RFID Component

[ESPHome](https://esphome.io/) external component for the [JRD-4035 UHF RFID
reader module](https://shop.m5stack.com/products/uhf-rfid-unit-jrd-4035).

## Features

- Continuous tag polling with checksum-validated frame parsing, driven by
  ESPHome's native `loop()` (no blocking reads, no Arduino framework
  dependency).
- `on_tag` / `on_tag_removed` automation triggers, exposing each tag's EPC
  and RSSI.
- Per-EPC `binary_sensor` entities (e.g. for badge/keycard presence).
- Optional `text_sensor` (last seen EPC) and `sensor` (last seen RSSI).
- Configurable operating region and transmit power.
- Compatible with ESP-IDF and Arduino framework.

## Installation

Reference this repository from your ESPHome YAML configuration:

```yaml
external_components:
  - source: github://snoack/esphome-jrd4035
```

During development, you can instead point at a local checkout:

```yaml
external_components:
  - source:
      type: local
      path: components
```

## Wiring and basic usage

Connect the JRD-4035's UART pins to any free UART-capable GPIO pair on your
ESP32, and configure ESPHome's `uart` component accordingly. The module
communicates at **115200 baud**:

```yaml
uart:
  tx_pin: 17
  rx_pin: 16
  baud_rate: 115200

jrd4035:
  id: rfid_reader
  uart_id: uart_bus  # only needed if you have more than one `uart:` bus
  region: europe
  power: 26
  timeout: 1500ms
  on_tag:
    - logger.log:
        format: "Tag seen: %s (RSSI %d dBm)"
        args: [x.c_str(), rssi]
  on_tag_removed:
    - logger.log:
        format: "Tag gone: %s"
        args: [x.c_str()]
```

### Configuration variables

- **id** (*Optional*, [ID](https://esphome.io/guides/configuration-types#id)):
  Manually specify the ID used for code generation and for referencing this
  hub from `binary_sensor`/`text_sensor`/`sensor` entries below.
- **region** (*Optional*, string): The reader's operating region, which
  determines its UHF frequency band, channel plan, and legally-allowed
  transmit power. One of:
  - `china_900mhz`
  - `china_800mhz`
  - `america`
  - `europe`
  - `south_korea`

  If omitted, the region is left as whatever the module is already
  configured for (factory default, or whatever a previous session set) —
  the component will not send a region-setting command at all. Setting this
  to the wrong region risks transmitting outside your country's legal RF
  limits, so it's recommended to set it explicitly.
- **power** (*Optional*, float): Transmit power in dBm, from `0` to `26`
  (`26` is the module's documented maximum, and also this option's default).
  Unlike `region`, this is always sent to the module on every boot, so it's
  always explicitly (re-)applied regardless of any prior configuration.
- **timeout** (*Optional*,
  [Time](https://esphome.io/guides/configuration-types#config-time)):
  How long a tag may go unseen before it's considered removed and
  `on_tag_removed` fires / its `binary_sensor` turns off. The JRD-4035 has no
  native "tag left the field" notification (unlike e.g. RC522's I2C presence
  polling), so removal is inferred purely from a per-tag last-seen timeout.
  Defaults to `1500ms`.
- **on_tag** (*Optional*,
  [Automation](https://esphome.io/guides/automations#automation)): Triggered
  whenever a tag starts being seen (i.e. wasn't already present). The
  automation receives two parameters: the tag's EPC as a hex string
  (`std::string`), and its RSSI in dBm (`int8_t`).
- **on_tag_removed** (*Optional*,
  [Automation](https://esphome.io/guides/automations#automation)): Triggered
  when a previously-seen tag hasn't been seen for longer than `timeout`. The
  automation receives the same two parameters as `on_tag` (RSSI is reported
  as `0`, since the tag is no longer being read).

## Querying tag presence from C++ lambdas

`get_present_tag(const std::string &epc)` returns an `optional<SeenTag>` which
is non-empty while the tag is present. `SeenTag` exposes `rssi_dbm` (`int8_t`)
and `last_seen_ms` (`uint32_t`):

```yaml
on_tag:
  - lambda: |-
      auto tag = id(rfid_reader).get_present_tag(x);
      if (tag) {
        ESP_LOGI("rfid", "EPC %s present, RSSI %d dBm, last seen %u ms ago",
                 x.c_str(), tag->rssi_dbm, millis() - tag->last_seen_ms);
      }
```

## `binary_sensor`

Exposes a binary sensor that turns on while a specific, known EPC is
present in the field:

```yaml
binary_sensor:
  - platform: jrd4035
    jrd4035_id: rfid_reader  # only needed if you have more than one `jrd4035:` hub
    epc: "300754230AC2004500000001"
    name: "Badge 1 Present"
```

- **epc** (**Required**, string): The tag's EPC, as a contiguous hex string
  (case-insensitive, even number of characters).
- All other options from
  [Binary Sensor](https://esphome.io/components/binary_sensor/index).

## `text_sensor`

Exposes the EPC of the most recently seen tag, of any kind:

```yaml
text_sensor:
  - platform: jrd4035
    jrd4035_id: rfid_reader
    last_epc:
      name: "Last Seen EPC"
```

## `sensor`

Exposes the RSSI (in dBm) of the most recently seen tag:

```yaml
sensor:
  - platform: jrd4035
    jrd4035_id: rfid_reader
    last_rssi:
      name: "Last Seen RSSI"
```

## Full example

See [`jrd4035-test.yaml`](jrd4035-test.yaml) for a complete, validated
example configuration (replace the WiFi/API/OTA placeholders before
flashing).

## Protocol references

- [M5Unit-UHF-RFID](https://github.com/m5stack/M5Unit-UHF-RFID) (deprecated
  Arduino library, used as an implementation reference)
- [Unit RFID-UHF Protocol](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/842/Unit-RFID-UHF-Protocol-EN.pdf)
  (M5Stack's official protocol document)

## License

[MIT](LICENSE)
