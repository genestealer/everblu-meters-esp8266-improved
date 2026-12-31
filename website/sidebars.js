// @ts-check
// The website's sidebar. Page ids are paths from the repository root without
// ".md"; the pages themselves are listed in site-pages.js.

const doc = (id, label) => ({type: 'doc', id, label});

/** @type {import('@docusaurus/plugin-content-docs').SidebarsConfig} */
const sidebars = {
  guide: [
    {
      type: 'category',
      label: 'Introduction',
      collapsed: false,
      items: [
        doc('docs/getting-started/meters', 'Will it work with my meter?'),
        doc('docs/getting-started/choose', 'ESPHome or MQTT?'),
      ],
    },
    {
      type: 'category',
      label: 'Get started',
      collapsed: false,
      items: [
        doc('docs/getting-started/esphome', 'With ESPHome (recommended)'),
        doc('docs/getting-started/mqtt', 'With MQTT'),
      ],
    },
    {
      type: 'category',
      label: 'Hardware',
      collapsed: false,
      items: [
        doc('docs/getting-started/parts', 'What to buy'),
        doc('docs/getting-started/wiring', 'Wiring'),
        doc('docs/HARDWARE', 'Pins for every board'),
      ],
    },
    {
      type: 'category',
      label: 'Using it',
      collapsed: false,
      items: [
        doc('docs/getting-started/wake-hours', 'When the meter answers'),
        doc('docs/getting-started/frequency', 'Frequency calibration'),
        doc('docs/HOME_ASSISTANT', 'Readings in Home Assistant'),
        doc('ESPHOME/docs/ESPHOME_HOME_ASSISTANT_INTEGRATION', 'ESPHome sensors and history'),
        doc('docs/GAS_METER_CONFIGURATION', 'Gas meters'),
        doc('docs/TROUBLESHOOTING', 'Troubleshooting'),
        doc('docs/getting-started/faq', 'FAQ'),
      ],
    },
    {
      type: 'category',
      label: 'Reference',
      collapsed: true,
      items: [
        doc('ESPHOME/README', 'ESPHome options'),
        doc('ESPHOME/docs/UPGRADING', 'Upgrading ESPHome'),
        doc('docs/MQTT_FIRMWARE', 'MQTT settings'),
        doc('docs/MQTT_TOPICS', 'MQTT topics'),
        doc('docs/protocol/RADIAN_READ_PROTOCOL', 'RADIAN read protocol'),
        doc('docs/protocol/FIRMWARE_DIFFERENCES', 'Firmware and protocol differences'),
        doc('docs/protocol/SOURCES', 'Protocol sources'),
        doc('docs/LEGAL_NOTICE', 'Legal notice'),
        doc('docs/README', 'All documentation'),
      ],
    },
  ],
};

export default sidebars;
