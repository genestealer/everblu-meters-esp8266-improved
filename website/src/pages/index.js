// The website's home page.

import React from 'react';
import clsx from 'clsx';
import Link from '@docusaurus/Link';
import Layout from '@theme/Layout';
import boardPhoto from '@site/../docs/images/board2.jpg';
import meterPhoto from '@site/../docs/images/meter.jpg';
import styles from './index.module.css';

function Hero() {
  return (
    <header className={clsx('hero', styles.hero)}>
      <div className="container">
        <h1 className="hero__title">Read your water or gas meter in Home Assistant</h1>
        <p className="hero__subtitle">
          For Itron EverBlu Cyble meters. A small device you build from two cheap boards asks the
          meter for its reading by radio once a day and passes it to Home Assistant.
        </p>
        <div className={styles.buttons}>
          <Link className="button button--primary button--lg" to="/docs/getting-started/esphome">
            Get started with ESPHome (recommended)
          </Link>
          <Link className="button button--secondary button--lg" to="/docs/getting-started/mqtt">
            Get started with MQTT
          </Link>
        </div>
        <p className={styles.check}>
          New here? First check{' '}
          <Link to="/docs/getting-started/meters">will it work with my meter?</Link>
        </p>
      </div>
    </header>
  );
}

function WhatItDoes() {
  return (
    <section className={styles.section}>
      <div className="container">
        <div className="row">
          <div className="col col--6">
            <h2>What it does</h2>
            <p>
              You need an ESP32 or ESP8266 Wi-Fi board and a CC1101 433 MHz radio module, joined by
              eight wires. Buy boards with their pins already fitted and a radio with a screw-on
              aerial and you will not need to solder. You get:
            </p>
            <ul>
              <li>Total water use in litres, or gas in m³, for the Home Assistant Energy dashboard.</li>
              <li>
                How many months the meter's battery has left, the meter's wake hours and up to 13
                months of history stored in the meter.
              </li>
              <li>Alarms the meter reports, such as leak and backflow.</li>
              <li>
                A daily reading on the days you choose, plus a button to read the meter whenever it
                is awake.
              </li>
              <li>A Diagnostic Report button that checks the wiring and the radio for you.</li>
              <li>Updates over Wi-Fi.</li>
            </ul>
          </div>
          <div className="col col--6">
            <img
              className={styles.photo}
              src={boardPhoto}
              alt="A finished device: an ESP board and a CC1101 radio module in a small case"
            />
          </div>
        </div>
      </div>
    </section>
  );
}

function WillItWork() {
  return (
    <section className={clsx(styles.section, styles.shaded)}>
      <div className="container">
        <div className="row">
          <div className="col col--6">
            <img
              className={styles.photo}
              src={meterPhoto}
              alt="An Itron EverBlu Cyble Enhanced radio module fitted to a water meter"
            />
          </div>
          <div className="col col--6">
            <h2>Will it work with my meter?</h2>
            <p>
              It works with the <strong>Itron EverBlu Cyble Enhanced</strong> radio module on water
              and gas meters. That is the plastic unit clipped onto the meter over its dial. Some
              related Itron modules probably work too. The AnyQuest Cyble Basic often does not
              answer. Cyble 5 and wireless M-Bus modules use other radio systems and do not work.
            </p>
            <p>Read the name on the module's label before you buy anything.</p>
            <Link className="button button--primary" to="/docs/getting-started/meters">
              Check your meter
            </Link>
          </div>
        </div>
      </div>
    </section>
  );
}

function ChooseYourBuild() {
  return (
    <section className={styles.section}>
      <div className="container">
        <h2>Choose your build</h2>
        <p>
          There are two ways to build the device. Both use the same radio code and give the same
          readings.
        </p>
        <div className="row">
          <div className="col col--6">
            <div className={clsx('card', styles.card)}>
              <div className="card__header">
                <h3>ESPHome (recommended)</h3>
              </div>
              <div className="card__body">
                <p>
                  For Home Assistant users. You copy a few lines into the ESPHome Device Builder in
                  Home Assistant and it builds and installs the firmware for you. No code to write.
                </p>
              </div>
              <div className="card__footer">
                <Link className="button button--primary button--block" to="/docs/getting-started/esphome">
                  Get started with ESPHome
                </Link>
              </div>
            </div>
          </div>
          <div className="col col--6">
            <div className={clsx('card', styles.card)}>
              <div className="card__header">
                <h3>MQTT</h3>
              </div>
              <div className="card__body">
                <p>
                  You build the firmware on your computer with VS Code and PlatformIO. The device
                  sends its readings to an MQTT broker, where Home Assistant or another system picks
                  them up.
                </p>
              </div>
              <div className="card__footer">
                <Link className="button button--secondary button--block" to="/docs/getting-started/mqtt">
                  Get started with MQTT
                </Link>
              </div>
            </div>
          </div>
        </div>
        <p className={styles.more}>
          Not sure? <Link to="/docs/getting-started/choose">Compare them side by side</Link>.
        </p>
      </div>
    </section>
  );
}

function Steps() {
  return (
    <section className={clsx(styles.section, styles.shaded)}>
      <div className="container">
        <h2>The steps</h2>
        <ol className={styles.steps}>
          <li>
            <Link to="/docs/getting-started/meters">Check your meter</Link> and write down the code
            under the barcode.
          </li>
          <li>
            <Link to="/docs/getting-started/parts">Buy the parts</Link>: an ESP32 DevKit (or a Wemos
            D1 Mini), a CC1101 radio module and some jumper wires.
          </li>
          <li>
            <Link to="/docs/getting-started/wiring">Wire them together</Link>.
          </li>
          <li>
            Install the firmware with{' '}
            <Link to="/docs/getting-started/esphome">ESPHome</Link> or{' '}
            <Link to="/docs/getting-started/mqtt">MQTT</Link>.
          </li>
          <li>
            Take the first reading on a weekday during the day.{' '}
            <Link to="/docs/getting-started/wake-hours">Most meters only answer then</Link>.
          </li>
        </ol>
      </div>
    </section>
  );
}

function BeforeYouStart() {
  return (
    <section className={styles.section}>
      <div className="container">
        <h2>Before you start</h2>
        <p>
          The meter counts every reading. Your water or gas company may compare that count with its
          own records. The <Link to="/docs/getting-started/faq">FAQ</Link> explains what to do if
          they ask.
        </p>
        <p>
          Only use this on a meter you are responsible for, at your own risk. Read the{' '}
          <Link to="/docs/LEGAL_NOTICE">legal notice</Link> first.
        </p>
      </div>
    </section>
  );
}

export default function Home() {
  return (
    <Layout
      title="Read your EverBlu Cyble meter in Home Assistant"
      description="Read an Itron EverBlu Cyble water or gas meter by radio with an ESP32 or ESP8266 and a CC1101, and see the readings in Home Assistant.">
      <Hero />
      <main>
        <WhatItDoes />
        <WillItWork />
        <ChooseYourBuild />
        <Steps />
        <BeforeYouStart />
      </main>
    </Layout>
  );
}
