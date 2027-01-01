# Frequently asked questions

## Why does it only work on weekdays during the day?

The meter's radio sleeps most of the time to save its battery and only listens during its wake hours. Many meters listen on weekdays only, roughly 08:00 to 16:00. See [When the meter answers](wake-hours.md).

## Will my water or gas company notice?

The meter counts every reading in a **read counter** (the Read Counter sensor). It goes up by one with each reading and wraps from 255 back to 0. Reading the meter daily pushes it higher than the company expects. Most companies never look at it. If yours does, they can read the dial by eye instead, or you can make extra readings until the counter wraps round to the value they expect. Note the counter on the first day so you have it. A frequency scan that finds the meter moves the counter by about 20 in one go (see [What a scan costs the meter](frequency.md#what-a-scan-costs-the-meter)).

## Is this legal?

Only use it on a meter you are responsible for, at your own risk. In the UK, section 48 of the Wireless Telegraphy Act 2006 can make it an offence to intercept radio transmissions not intended for you. The meter's replies are addressed to the utility. Read the [legal notice](../LEGAL_NOTICE.md) before you start.

## How often is it read? Can I read it more often?

Once a day, on the days in your schedule. You can also press the reading button whenever the meter is awake. There is no setting for several automatic readings a day. Each reading uses a little of the meter's battery and adds one to its read counter, so do not set up automations that press the button every few minutes.

## Will it drain the meter's battery?

Each reading makes the meter's radio transmit, which uses some battery. The module is designed to send a reading every day to the company's own network, so one reading a day is a light load. The battery sensor shows how many months the meter expects its battery to last.

Frequency scans are the exception. Every step of a scan asks for a reading, and a scan can take from about 15 to over 200 steps. Each request the meter hears wakes it. Only scan when readings fail and never on a timer or from an automation. See [What a scan costs the meter](frequency.md#what-a-scan-costs-the-meter).

## Why is my reading in litres, or in m³?

The reading is in litres when you set the meter type to water and in cubic metres (m³) when you set it to gas. The device uses the pulse value in each reading (how many litres one count of the meter is) to scale the count. If a gas reading is out by a factor of 10 or 100, see [gas meter configuration](../GAS_METER_CONFIGURATION.md).

## Do I need to scan for the frequency?

Usually not. See [Frequency calibration in plain words](frequency.md). Each scan wakes the meter many times, so do not run scans often.

## How far from the meter should the device be?

1 to 5 m. Not closer than about 0.5 m: right next to the meter the signal is so strong that every reading fails.

## Can one device read two meters?

With ESPHome, yes: see the [several-meters example](../../ESPHOME/example-multi-meter.yaml). The MQTT build reads one meter per device.

## Can I move from MQTT to ESPHome without losing history?

Yes. See [moving history to a new sensor](../HOME_ASSISTANT.md#moving-history-to-a-new-sensor). Both builds use the same pins. Only an ESP32 built for MQTT before v3.8.0 needs one wire moved: chip select (CSN) from GPIO 5 to GPIO 25. See [Wiring](wiring.md).

## Do I need Home Assistant?

The ESPHome build does. The MQTT build works with any system that reads MQTT. Home Assistant finds it on its own through MQTT discovery.

## Can I download ready-made firmware?

No. With ESPHome, Home Assistant builds the firmware for you from your settings. With MQTT, you build it on your computer.

## Does the meter send readings by itself?

Not to this device. It only answers when asked, and only during its wake hours. That is why the device has a radio that can transmit as well as receive.

## My meter is an AnyQuest, a Cyble 5 or another make

See [Will it work with my meter?](meters.md).

## Which ESP board should I buy?

An ESP32 DevKit or a Wemos D1 Mini. Both are cheap and both are documented step by step. See [What to buy](parts.md).

## It still does not work

Press the **Diagnostic Report** button, then work through [Troubleshooting](../TROUBLESHOOTING.md). If you are still stuck, ask in [Discussions](https://github.com/genestealer/everblu-meters-esp8266-improved/discussions) and include the report.
