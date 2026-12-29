interface Wire {
  /** The GPIO number on the chip. Left out for power, ground and connectors. */
  pin?: number;
  to: string;
  use: string;
}
interface HardwarePart {
  name: string;
  text: string;
  wires: Wire[];
}

/**
 * The real parts, from the parts list and docs/firmware.md. A test compares the pins with the
 * firmware.
 */
export const hardware = {
  board: {
    name: "Board with radio",
    text: "A XIAO ESP32S3, a computer about as big as a thumb, with a LoRa radio plugged onto it. It runs the C++ code and keeps the readings in its memory. The other parts connect to its pins, the metal contacts along the edges. Each pin has a number, such as GPIO2.",
    wires: [{ to: "Connector under the board", use: "Radio" }],
  },
  probes: {
    name: "Temperature probes",
    text: "Two DS18B20 sensors in steel tubes. One sits in the load, the other measures the air outside. They share one data wire, and the board calls each by the number it got in the factory.",
    wires: [
      { pin: 2, to: "GPIO2", use: "Data of both probes, with a resistor to 3.3 V" },
      { to: "3.3 V and ground", use: "Power" },
    ],
  },
  lid: {
    name: "Lid switch and magnet",
    text: "The magnet is on the lid and the switch is on the edge of the box. With the lid closed, the magnet holds the switch closed. When the lid opens, the switch opens and the board sees the voltage on its pin change. The lid itself has no wire.",
    wires: [
      { pin: 44, to: "GPIO44", use: "One wire of the switch" },
      { to: "Ground", use: "The other wire" },
    ],
  },
  display: {
    name: "Display",
    text: "Shows the temperature and the warnings, behind the clear front of the logger's case. It reflects daylight and has no light of its own.",
    wires: [
      { pin: 3, to: "GPIO3", use: "Tells the display that the data is for it" },
      { pin: 7, to: "GPIO7", use: "Clock, shared with the radio" },
      { pin: 9, to: "GPIO9", use: "Data, shared with the radio" },
      { to: "3.3 V and ground", use: "Power" },
    ],
  },
  button: {
    name: "Button with light",
    text: "One metal button for the menu and for stopping the sound of an alarm. The ring around it lights up during an alarm.",
    wires: [
      { pin: 4, to: "GPIO4", use: "Button, connected to ground while pressed" },
      { pin: 5, to: "GPIO5", use: "Light" },
      { to: "Ground", use: "Shared by button and light" },
    ],
  },
  buzzer: {
    name: "Buzzer",
    text: "Makes the sound of an alarm, until someone presses the button.",
    wires: [
      {
        pin: 6,
        to: "GPIO6",
        use: "Sounds while this pin is low. A resistor to 3.3 V keeps it silent while the board starts",
      },
      { to: "3.3 V and ground", use: "Power" },
    ],
  },
  batteries: {
    name: "Batteries",
    text: "Three lithium AA cells in a holder. A diode, a part that lets current through in one direction, keeps power from a USB cable out of them.",
    wires: [
      { to: "5V pin, through the diode", use: "Power for the logger" },
      { pin: 1, to: "GPIO1, through two resistors", use: "Measures the voltage, halved" },
      { to: "Ground", use: "Minus side" },
    ],
  },
  antenna: {
    name: "Antenna",
    text: "Sends the readings to the gateway at 868 MHz and receives its answers. It stands outside the case, and a short cable runs to the radio.",
    wires: [{ to: "Antenna socket of the radio", use: "Radio signal" }],
  },
  gateway: {
    name: "Gateway",
    text: "A second board of the same kind, with its own antenna. It receives the readings and passes them to a computer, which shows the dashboard.",
    wires: [{ to: "USB cable to the computer", use: "Power and readings" }],
  },
  box: {
    name: "Cool box",
    text: "An ordinary cool box with ice packs. The load probe goes inside. The lid switch is on the outside, just below the magnet on the lid.",
    wires: [],
  },
} satisfies Record<string, HardwarePart>;

export type HardwareName = keyof typeof hardware;
export const hardwareNames = Object.keys(hardware) as HardwareName[];
export const wiresOf = (part: HardwareName): Wire[] => hardware[part].wires;
export const pinsOf = (part: HardwareName): number[] =>
  wiresOf(part).flatMap(({ pin }) => pin ?? []);
