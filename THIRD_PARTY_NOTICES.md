# Third-party notices

The MIT licence in [LICENSE.md](LICENSE.md) covers this project's own code. It does not cover the material below.

## radian_trx

`radian_trx` is a 2017 Raspberry Pi program that reads Itron EverBlu Cyble meters through a CC1101. It was published as a password-protected download on the La Maison Simon wiki. Its author is not named. Each file carries this notice:

```text
the radian_trx SW shall not be distributed  nor used for commercial product
it is exposed just to demonstrate CC1101 capability to reader water meter indexes
there is no Warranty on radian_trx SW
```

- **Reference copy.** [`docs/datasheets/maison-simon/radian_trx/`](docs/datasheets/maison-simon/radian_trx/) holds the files as published. It is kept as a record of where this project started and is not compiled or shipped. Source and history: [SOURCE.md](docs/datasheets/maison-simon/SOURCE.md).
- **Derived code.** This project descends from radian_trx through [neutrinus/everblu-meters](https://github.com/neutrinus/everblu-meters) and [psykokwak's ESP8266 port](https://github.com/psykokwak-com/everblu-meters-esp8266). Parts of `src/core/cc1101.cpp`, `src/core/utils.cpp`, `src/core/utils.h` and `src/core/crc_kermit.cpp` (and their copies in `ESPHOME-release/`) still derive from it: 21 of its 32 functions are still defined or called there. Those parts are not covered by the MIT licence and keep the notice above. A clean-room rewrite from this project's own protocol description is planned so the notice can be removed ([#224](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/224)).

## wiringPi

`wiringPi.h` and `wiringPiSPI.h` in the reference copy are from [wiringPi](https://projects.drogon.net/raspberry-pi/wiringpi/), copyright 2012 to 2016 Gordon Henderson, under the GNU Lesser General Public License v3 or later.

## Reference material

The datasheets, product sheets and saved web pages in `docs/datasheets/` belong to their publishers (Texas Instruments, Itron, the Radian Association and the La Maison Simon wiki) and are included for reference. [docs/datasheets/README.md](docs/datasheets/README.md) lists each one with its source.
