"""TM1617 pushbutton reader library for MicroPython (STB/CLK/DIO interface).

Usage::

    from tm1617keys import TM1617Keys

    keys = TM1617Keys(stb_pin=0, clk_pin=1, dio_pin=2)
    keys.read_buttons()    # (True, False, False) -> button 1 pressed
    keys.read_button(2)    # True / False
    keys.pressed_button()  # 1, 2, 3 or None
    keys.read_keys_raw()   # [b1, b2, b3, b4, b5] raw key-scan bytes
"""

import machine
import time

CMD_READ_KEY = 0x42   # Data command: read key-scan data
KEY_BYTES = 5         # the chip returns BYTE1..BYTE5; never read more

# (byte index, bit mask) of each pushbutton within the 5 key bytes.
# Button 1 -> BYTE3 bit 0, button 2 -> BYTE4 bit 0, button 3 -> BYTE5 bit 0.
BUTTON_KEY_MAP = (
    (2, 0x01),   # button 1
    (3, 0x01),   # button 2
    (4, 0x01),   # button 3
)


class TM1617Keys:
    def __init__(self, stb_pin, clk_pin, dio_pin):
        self._stb = machine.Pin(stb_pin, machine.Pin.OUT, value=1)
        self._clk = machine.Pin(clk_pin, machine.Pin.OUT, value=1)
        # DIO starts as an output and is switched to an input to read.
        self._dio = machine.Pin(dio_pin, machine.Pin.OUT, value=1)

    # ------------------------------------------------------------------
    # Low-level bus
    # ------------------------------------------------------------------

    def _delay(self):
        """Keep within the chip's clock limits (max ~1 MHz)."""
        time.sleep_us(2)

    def _write_byte(self, byte_data):
        """Shift out one byte, LSB first."""
        self._dio.init(mode=machine.Pin.OUT)
        for i in range(8):
            self._clk.value(0)
            self._dio.value((byte_data >> i) & 0x01)
            self._delay()
            self._clk.value(1)
            self._delay()

    def _read_byte(self):
        """Clock in one byte, LSB first."""
        byte_data = 0
        # The TM1617 drives DIO open-drain when returning key data, so the
        # Pico side must be an input with a pull-up.
        self._dio.init(mode=machine.Pin.IN, pull=machine.Pin.PULL_UP)
        self._delay()
        for i in range(8):
            self._clk.value(0)
            self._delay()          # chip outputs data on the falling edge
            if self._dio.value():
                byte_data |= (1 << i)
            self._clk.value(1)
            self._delay()
        return byte_data

    # ------------------------------------------------------------------
    # Public API
    # ------------------------------------------------------------------

    def read_keys_raw(self):
        """Return the 5 raw key-scan bytes [BYTE1..BYTE5]."""
        self._stb.value(0)
        self._delay()
        self._write_byte(CMD_READ_KEY)
        data = [self._read_byte() for _ in range(KEY_BYTES)]
        self._stb.value(1)
        self._delay()
        return data

    def read_buttons(self):
        """Return a tuple of pressed states (True/False) for buttons 1-3."""
        data = self.read_keys_raw()
        return tuple(bool(data[index] & mask) for index, mask in BUTTON_KEY_MAP)

    def read_button(self, button):
        """Return True if pushbutton 1, 2 or 3 is currently pressed."""
        if button < 1 or button > len(BUTTON_KEY_MAP):
            raise ValueError("button must be 1..%d" % len(BUTTON_KEY_MAP))
        index, mask = BUTTON_KEY_MAP[button - 1]
        return bool(self.read_keys_raw()[index] & mask)

    def pressed_button(self):
        """Return the number (1-3) of the pressed button, or None.

        Returns None if no button, or more than one button, is pressed.
        """
        states = self.read_buttons()
        if sum(states) != 1:
            return None
        return states.index(True) + 1
