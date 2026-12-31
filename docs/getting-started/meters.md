# Will it work with my meter?

Check this before you buy anything.

This project reads Itron water and gas meters that have a Cyble radio module speaking Itron's RADIAN protocol on 433 MHz. The module is the plastic unit clipped onto the meter over its dial. It has its own label with the module's name, a barcode and a code under the barcode.

![Itron EverBlu Cyble Enhanced module on a water meter](../images/meter.jpg)

<!-- Photo needed: a meter with the module and its label circled, so readers can see where to look. -->

## Supported modules

| Module | Does it work? | What we know |
| --- | --- | --- |
| Itron EverBlu Cyble Enhanced (water or gas) | Yes | The project was developed and tested on this module. Seen working on modules made in 2014 and 2020. Modules made from 2011 onwards should behave the same. |
| Itron EverBlu Cyble | Probably | Itron's paperwork gives it the same radio protocol. Nobody has confirmed it here yet. |
| Itron AnyQuest Cyble Enhanced | Probably | As above. |
| Itron AnyQuest Cyble Basic | Mixed reports | One user read a v1.1 module in 2023 with the project this one grew from. Several others with v1.1 modules get no answer at all. See [#156](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/156) (AnyQuest Cyble Basic: no response). |
| Any Cyble module made before 2011 | Not tested | Itron's own handheld reader sends these older modules one extra message that this firmware does not send. See the [protocol description](../protocol/RADIAN_READ_PROTOCOL.md#3-radio-layer-summary). |
| Itron Cyble 5, or a module marked "wM-Bus", "OMS" or "LPWAN" | No | These use other radio systems, such as wireless M-Bus or LoRaWAN, not RADIAN. |
| Meters from other makers | No | This project only speaks Itron's RADIAN protocol. |

If you try a module marked "probably" or "not tested", please tell us how it went in [Discussions](https://github.com/genestealer/everblu-meters-esp8266-improved/discussions), whether it worked or not.

The project was developed on meters in the UK. The protocol was first documented on a French wiki.

## How to tell which module you have

Read the name on the module's label. The label should also say 433 MHz.

- **"EverBlu Cyble Enhanced"**: supported.
- **"AnyQuest Cyble Basic"**: may not answer. Read [#156](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/156) first.
- **"Cyble 5", "wM-Bus", "OMS" or "LPWAN"**: not supported.
- **No Itron name at all, or 868 MHz on the label**: not supported.

<!-- Photo needed: close-up of an EverBlu Cyble Enhanced label. -->
<!-- Photo needed: close-up of an AnyQuest Cyble Basic label, for comparison. -->
<!-- Photo needed: close-up of a Cyble 5 or wM-Bus module label, for comparison. -->

If you cannot tell, ask in [Discussions](https://github.com/genestealer/everblu-meters-esp8266-improved/discussions) with a photo of the label. Cover or blur the serial number first.

## Write down the meter code

The device needs the code printed **under the barcode** on the module's label. It is the meter's address: a wrong code gets no answer at all.

![Cyble meter label](../images/meter_label.jpg)

- The format is `YY-SSSSSSS-NNN`, for example `99-1234567-174`: a two-digit year, the serial number, then a three-digit check number.
- Keep the dashes when you type it in.
- The last three digits are optional. If you give them, the device checks them against the rest of the code at start-up and warns you if you mistyped it.
- Do not use the date printed further down the label (such as `11/2023`).
- Some AnyQuest Cyble Basic modules show a year that cannot be right, such as 67 on a module made in 2017. Type the code exactly as printed. If the meter never answers, add your details to [#156](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/156).

Also note whether it is a **water** or a **gas** meter. You need both when you set up the device.

## Next steps

- [ESPHome or MQTT?](choose.md)
- [What to buy](parts.md)
- [When the meter answers](wake-hours.md): read this before your first test.
