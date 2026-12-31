# When the meter answers and when readings happen

## The meter only listens at certain times

The meter's radio runs on a battery that has to last many years. To save it, the radio sleeps most of the time and only listens for a reader during its **wake hours**. The water or gas company sets these hours.

- Many meters listen only on **weekdays**, during working hours, roughly 08:00 to 16:00. The exact hours differ from meter to meter.
- Outside its wake hours the meter does not answer at all. Nothing is broken: it is asleep.
- Plan your first test for a **weekday between about 09:00 and 15:00** your time. If you build the device in the evening or at a weekend, wait until then before you decide it does not work.

After the first good reading, these sensors show your meter's hours:

| Sensor | Shows | ESPHome key |
| --- | --- | --- |
| Wake Time (Local) | When the meter starts listening, in local time | `wake_time_local` |
| Sleep Time (Local) | When it stops | `sleep_time_local` |
| Next Wake | The next time it starts listening | `next_wake_time` |
| Next Sleep | The next time it stops | `next_sleep_time` |

The MQTT build always has these sensors. In ESPHome the packages include all four. In a configuration you wrote yourself, add the ones you want under `everblu_meter:`.

"Local" means UTC plus the [time zone setting](#the-time-zone-setting). While that setting is still 0, these sensors show UTC.

The meter does not say which days it listens, so the device cannot find that out for you.

## The time zone setting

The device gets UTC from the internet (MQTT) or from Home Assistant (ESPHome). **UTC** is the world reference time. The UK uses UTC in winter and UTC+1 in summer.

The time zone setting tells the device how far your local time is from UTC, in **minutes**. It starts at 0.

| Build | Setting | Examples |
| --- | --- | --- |
| MQTT | `TIMEZONE_OFFSET_MINUTES` | `0` UK in winter, `60` UK in summer or Central Europe in winter, `-300` New York in winter |
| ESPHome | `timezone_offset` | the same numbers |

It is used for two things:

- the day of the week, so a "Monday" reading happens on your Monday;
- the local times shown on the wake-hours sensors.

It does **not** change for summer time. Either change it when the clocks change, or pick one value and keep it; for half of the year the local times shown are then one hour out. ESPHome's own `timezone:` setting under `time:` is not used for any of this.

Outside the UK, set it before your first reading.

## The daily reading

Once set up, the device reads the meter by itself once a day, on the days in its schedule.

| Setting | Default | MQTT (`private.h`) | ESPHome (YAML) |
| --- | --- | --- | --- |
| Days | Monday to Friday | `DEFAULT_READING_SCHEDULE` | `reading_schedule` |
| Time, in UTC | 10:00 | `DEFAULT_READING_HOUR_UTC`, `DEFAULT_READING_MINUTE_UTC` | `read_hour`, `read_minute` |
| Move the time into the wake hours | On | `AUTO_ALIGN_READING_TIME` | `auto_align_time` |

The days can be `Monday-Friday`, `Monday-Saturday`, `Monday-Sunday` or a single day such as `Wednesday`. Choose more days only if you know your meter answers on them.

The read time is in UTC and stays at the same UTC time all year, whatever the time zone setting. In the UK a reading at 10:00 UTC happens at 10:00 in winter and 11:00 in summer.

### The read time moves by itself

After the first successful scheduled reading, the device moves its read time into the meter's wake hours. It uses the meter's own clock to work out the hours, even if that clock is wrong. Where in the wake hours it lands:

- **ESPHome**: the middle (`auto_align_midpoint: true`, the default).
- **MQTT**: the start, as `private.example.h` ships with `AUTO_ALIGN_USE_MIDPOINT 0`. Set it to `1` for the middle. If the line is missing from your `private.h`, the firmware uses the middle.

Only a scheduled reading moves the time. A reading you start yourself with the button does not.

### When you need to set the time yourself

The first scheduled reading has to happen inside the wake hours for the time to move. At 10:00 UTC that works in the UK and much of Europe. Elsewhere, 10:00 UTC can fall outside your meter's hours, for example in the middle of the night.

If so:

1. Set the [time zone setting](#the-time-zone-setting) first.
2. Take one reading with the button during the day.
3. Look at Wake Time (Local) and Sleep Time (Local). They are now in your local time.
4. Pick a time between them, change it to UTC and set it as the read time.

For example, a meter that listens from 08:00 to 16:00 local time, in a place at UTC-5: 10:00 local is 15:00 UTC, so set the hour to 15.

## If a reading fails

The device tries again a few times, a few seconds apart. If the meter still does not answer, it waits for the next scheduled day. With the default settings the ESPHome build also runs one frequency scan at that point (see [Frequency calibration](frequency.md)). You can still take a reading by hand with the button. See [Troubleshooting](../TROUBLESHOOTING.md#meter-does-not-answer).
