# TM1617 LED display + key driver for MicroPython
# Protocol: TM1637-compatible 2-wire serial (CLK + DIO), LSB-first
#
# The TM1617 drives a 2-digit 7-segment LED display and reads 3 buttons.
#
# Command summary:
#   Data command   0x40  write data to display RAM, auto-increment address
#   Address command0xC0 + addr  set starting address (0x00, 0x01 for 2 digits)
#   Display control0x80 | (on<<3) | brightness  brightness 0-7, bit3 = on/off
#   Key read       0x42  read 1 byte of key data

from machine import Pin
import time


# ======================================================================
# TM1617LED: STB/CLK/DIO driver for the two-digit display
# ======================================================================

_LED_CMD_MODE_3G7S = 0x03   # Display mode: 3 grids / 7 segments (enables GRID7)
_LED_CMD_DATA      = 0x40   # Write mode, auto-increment address
_LED_CMD_ADDR      = 0xC0   # Display RAM address 00H
_LED_CMD_DISPLAY   = 0x88   # Display ON; OR with brightness 0-7
_LED_RAM_SIZE      = 14

# TM1617 Commands
CMD_READ_KEY = 0x42  # 01000010: Automatic address increment + Read key data

# Display RAM bytes for every number 00-99, written to addresses 0..3.
# Bytes 0-1 drive the ones digit, bytes 2-3 drive the tens digit.
digit_patterns = [
    [0xD0, 0x07, 0xD0, 0x07],  # 00
    [0x00, 0x05, 0xD0, 0x07],  # 01
    [0xE0, 0x06, 0xD0, 0x07],  # 02
    [0x60, 0x07, 0xD0, 0x07],  # 03
    [0x30, 0x05, 0xD0, 0x07],  # 04
    [0x70, 0x03, 0xD0, 0x07],  # 05
    [0xF0, 0x03, 0xD0, 0x07],  # 06
    [0x00, 0x07, 0xD0, 0x07],  # 07
    [0xF0, 0x07, 0xD0, 0x07],  # 08
    [0x70, 0x07, 0xD0, 0x07],  # 09
    [0xD0, 0x07, 0x00, 0x05],  # 10
    [0x00, 0x05, 0x00, 0x05],  # 11
    [0xE0, 0x06, 0x00, 0x05],  # 12
    [0x60, 0x07, 0x00, 0x05],  # 13
    [0x30, 0x05, 0x00, 0x05],  # 14
    [0x70, 0x03, 0x00, 0x05],  # 15
    [0xF0, 0x03, 0x00, 0x05],  # 16
    [0x00, 0x07, 0x00, 0x05],  # 17
    [0xF0, 0x07, 0x00, 0x05],  # 18
    [0x70, 0x07, 0x00, 0x05],  # 19
    [0xD0, 0x07, 0xE0, 0x06],  # 20
    [0x00, 0x05, 0xE0, 0x06],  # 21
    [0xE0, 0x06, 0xE0, 0x06],  # 22
    [0x60, 0x07, 0xE0, 0x06],  # 23
    [0x30, 0x05, 0xE0, 0x06],  # 24
    [0x70, 0x03, 0xE0, 0x06],  # 25
    [0xF0, 0x03, 0xE0, 0x06],  # 26
    [0x00, 0x07, 0xE0, 0x06],  # 27
    [0xF0, 0x07, 0xE0, 0x06],  # 28
    [0x70, 0x07, 0xE0, 0x06],  # 29
    [0xD0, 0x07, 0x60, 0x07],  # 30
    [0x00, 0x05, 0x60, 0x07],  # 31
    [0xE0, 0x06, 0x60, 0x07],  # 32
    [0x60, 0x07, 0x60, 0x07],  # 33
    [0x30, 0x05, 0x60, 0x07],  # 34
    [0x70, 0x03, 0x60, 0x07],  # 35
    [0xF0, 0x03, 0x60, 0x07],  # 36
    [0x00, 0x07, 0x60, 0x07],  # 37
    [0xF0, 0x07, 0x60, 0x07],  # 38
    [0x70, 0x07, 0x60, 0x07],  # 39
    [0xD0, 0x07, 0x30, 0x05],  # 40
    [0x00, 0x05, 0x30, 0x05],  # 41
    [0xE0, 0x06, 0x30, 0x05],  # 42
    [0x60, 0x07, 0x30, 0x05],  # 43
    [0x30, 0x05, 0x30, 0x05],  # 44
    [0x70, 0x03, 0x30, 0x05],  # 45
    [0xF0, 0x03, 0x30, 0x05],  # 46
    [0x00, 0x07, 0x30, 0x05],  # 47
    [0xF0, 0x07, 0x30, 0x05],  # 48
    [0x70, 0x07, 0x30, 0x05],  # 49
    [0xD0, 0x07, 0x70, 0x03],  # 50
    [0x00, 0x05, 0x70, 0x03],  # 51
    [0xE0, 0x06, 0x70, 0x03],  # 52
    [0x60, 0x07, 0x70, 0x03],  # 53
    [0x30, 0x05, 0x70, 0x03],  # 54
    [0x70, 0x03, 0x70, 0x03],  # 55
    [0xF0, 0x03, 0x70, 0x03],  # 56
    [0x00, 0x07, 0x70, 0x03],  # 57
    [0xF0, 0x07, 0x70, 0x03],  # 58
    [0x70, 0x07, 0x70, 0x03],  # 59
    [0xD0, 0x07, 0xF0, 0x03],  # 60
    [0x00, 0x05, 0xF0, 0x03],  # 61
    [0xE0, 0x06, 0xF0, 0x03],  # 62
    [0x60, 0x07, 0xF0, 0x03],  # 63
    [0x30, 0x05, 0xF0, 0x03],  # 64
    [0x70, 0x03, 0xF0, 0x03],  # 65
    [0xF0, 0x03, 0xF0, 0x03],  # 66
    [0x00, 0x07, 0xF0, 0x03],  # 67
    [0xF0, 0x07, 0xF0, 0x03],  # 68
    [0x70, 0x07, 0xF0, 0x03],  # 69
    [0xD0, 0x07, 0x00, 0x07],  # 70
    [0x00, 0x05, 0x00, 0x07],  # 71
    [0xE0, 0x06, 0x00, 0x07],  # 72
    [0x60, 0x07, 0x00, 0x07],  # 73
    [0x30, 0x05, 0x00, 0x07],  # 74
    [0x70, 0x03, 0x00, 0x07],  # 75
    [0xF0, 0x03, 0x00, 0x07],  # 76
    [0x00, 0x07, 0x00, 0x07],  # 77
    [0xF0, 0x07, 0x00, 0x07],  # 78
    [0x70, 0x07, 0x00, 0x07],  # 79
    [0xD0, 0x07, 0xF0, 0x07],  # 80
    [0x00, 0x05, 0xF0, 0x07],  # 81
    [0xE0, 0x06, 0xF0, 0x07],  # 82
    [0x60, 0x07, 0xF0, 0x07],  # 83
    [0x30, 0x05, 0xF0, 0x07],  # 84
    [0x70, 0x03, 0xF0, 0x07],  # 85
    [0xF0, 0x03, 0xF0, 0x07],  # 86
    [0x00, 0x07, 0xF0, 0x07],  # 87
    [0xF0, 0x07, 0xF0, 0x07],  # 88
    [0x70, 0x07, 0xF0, 0x07],  # 89
    [0xD0, 0x07, 0x70, 0x07],  # 90
    [0x00, 0x05, 0x70, 0x07],  # 91
    [0xE0, 0x06, 0x70, 0x07],  # 92
    [0x60, 0x07, 0x70, 0x07],  # 93
    [0x30, 0x05, 0x70, 0x07],  # 94
    [0x70, 0x03, 0x70, 0x07],  # 95
    [0xF0, 0x03, 0x70, 0x07],  # 96
    [0x00, 0x07, 0x70, 0x07],  # 97
    [0xF0, 0x07, 0x70, 0x07],  # 98
    [0x70, 0x07, 0x70, 0x07],  # 99
]

# Tens-digit pattern for the minus sign: only the middle (g) segment.
# Derived from the table above: "0" -> "8" differs by 0x20 in byte 0,
# so 0x20 is segment g.
_LED_MINUS = (0x20, 0x00)

# "Er" error text (tens digit = E, ones digit = r), built from the segment
# mapping implied by digit_patterns:
#   a=b1&0x02 b=b1&0x04 c=b1&0x01 d=b0&0x40 e=b0&0x80 f=b0&0x10 g=b0&0x20
_LED_E = (0xF0, 0x02)   # a, f, g, e, d
_LED_R = (0xA0, 0x00)   # e, g (lowercase r)

LED_MIN_NUMBER = -9
LED_MAX_NUMBER = 99

# Pushbutton indicator LEDs: anodes on SEG5, SEG6, SEG7 with GRID7 as the
# common cathode. GRID7 lives at display RAM address CCH, which is byte
# index 12 of the 14-byte auto-increment write. SEG5-SEG8 are bits 4-7.
_LED_BUTTON_1_RAM_INDEX = 12
_LED_BUTTON_1_BIT = 0x10

_LED_BUTTON_2_RAM_INDEX = 12
_LED_BUTTON_2_BIT = 0x40

_LED_BUTTON_3_RAM_INDEX = 13
_LED_BUTTON_3_BIT = 0x01

_LED_BUTTON_BITS = (0x01, 0x10, 0x20, 0x30, 0x40, 0x50)   # button 1, 2, 3, 4, 5, 6

# Key scan: after the read-key command the chip returns 5 bytes. Per the
# datasheet, KS5..KS10 (against K1) appear at bit 0 / bit 3 of bytes 3..5
# (0-based byte index 2..4). Button 1-3 are ASSUMED to be KS5, KS6, KS7;
# verify with read_keys_raw() and change this table if the board differs.
_LED_CMD_READ_KEY = 0x42
_LED_KEY_BYTES = 5
_BUTTON_KEY_MAP = (
    (2, 0x01),   # button 1 -> KS5
    (2, 0x08),   # button 2 -> KS6
    (3, 0x01),   # button 3 -> KS7
)


class TM1617LED:
    """
    Two-digit display driver (STB/CLK/DIO interface).

    Usage::

        display = TM1617LED(stb_pin=0, clk_pin=1, dio_pin=2)
        display.show_number(42)
        display.show_number(-9)
        display.set_button_led(1, True)   # light LED above button 1
    """

    def __init__(self, stb_pin, clk_pin, dio_pin, brightness=7):
        self._stb = Pin(stb_pin, Pin.OUT, value=1)
        self._clk = Pin(clk_pin, Pin.OUT, value=1)
        self._dio = Pin(dio_pin, Pin.OUT, value=1)
        self._brightness = brightness & 0x07
        # Shadow copy of display RAM so digit and button-LED writes
        # don't overwrite each other.
        self._ram = [0x00] * _LED_RAM_SIZE

        self._send_command(_LED_CMD_MODE_3G7S)
        self.clear()

    def _delay(self):
        time.sleep_us(2)

    def _write_byte(self, byte_data):
        """Shift out one byte, LSB first."""
        self._dio.init(mode=Pin.OUT)
        for i in range(8):
            self._clk.value(0)
            self._dio.value((byte_data >> i) & 0x01)
            self._delay()
            self._clk.value(1)
            self._delay()

    def _send_command(self, command):
        self._stb.value(0)
        self._delay()
        self._write_byte(command)
        self._stb.value(1)
        self._delay()

    def _write_ram(self, data):
        """
        Update display RAM starting at address 0 with data, then send the
        whole shadow RAM (auto-increment) so other bytes are preserved.
        """
        for i, b in enumerate(data):
            self._ram[i] = b & 0xFF
        self._send_command(_LED_CMD_DATA)
        self._stb.value(0)
        self._delay()
        self._write_byte(_LED_CMD_ADDR)
        for b in self._ram:
            self._write_byte(b)
        self._stb.value(1)
        self._delay()
        self._send_command(_LED_CMD_DISPLAY | self._brightness)

    def brightness(self, level):
        """Set brightness 0 (dimmest) to 7 (brightest) and turn display on."""
        self._brightness = level & 0x07
        self._send_command(_LED_CMD_DISPLAY | self._brightness)

    def off(self):
        """Turn the display off (RAM retained)."""
        self._send_command(0x80)

    def clear(self):
        """Zero all display RAM, blanking the display."""
        self._write_ram([0x00] * _LED_RAM_SIZE)

    def show_raw(self, ones_pattern, tens_pattern):
        """Write raw 2-byte patterns for the ones and tens digits."""
        self._write_ram(list(ones_pattern) + list(tens_pattern))

    def set_button_led(self, ramIdx, bit, on):
        """
        Turn the indicator LED above a pushbutton on or off.
        """
        value = self._ram[ramIdx]
        value = (value | bit) if on else (value & ~bit)
        self._ram[ramIdx] = value & 0xFF
        self._write_ram([])
        
    def set_button_1_led(self, on=True):
        """
        Turn the indicator LED above a pushbutton on or off.

        button: 1 Other LEDs and the digits are left unchanged.
        Raises ValueError for any other button number.
        """
        self.set_button_led(_LED_BUTTON_1_RAM_INDEX, _LED_BUTTON_1_BIT, on)
    
    def set_button_2_led(self, on=True):
        """
        Turn the indicator LED above a pushbutton on or off.

        button: 2 Other LEDs and the digits are left unchanged.
        Raises ValueError for any other button number.
        """
        self.set_button_led(_LED_BUTTON_2_RAM_INDEX, _LED_BUTTON_2_BIT, on)
        
    def set_button_3_led(self, on=True):
        """
        Turn the indicator LED above a pushbutton on or off.

        button: 3 Other LEDs and the digits are left unchanged.
        Raises ValueError for any other button number.
        """
        self.set_button_led(_LED_BUTTON_3_RAM_INDEX, _LED_BUTTON_3_BIT, on)

    def tm1617_delay(self):
        """Enforces chip timing limits (Max clock ~500kHz-1MHz)."""
        time.sleep_us(2)

    def write_byte(byte_data):
        """Shifts out 1 byte to the TM1617, LSB First."""
        global dio
        # Ensure DIO is configured as an output
        dio.init(mode=Pin.OUT)
        
        for i in range(8):
            clk.value(0)
            # Extract bit (LSB first)
            bit = (byte_data >> i) & 0x01
            dio.value(bit)
            tm1617_delay()
            
            clk.value(1)
            tm1617_delay()

    def read_byte(self):
        """Reads 1 byte from the TM1617, LSB First."""
        global dio
        byte_data = 0
        
        # CRITICAL: Switch Pico DIO pin to INPUT with a PULL-UP resistor
        # TM1617 has an open-drain output for reading keys
        self._dio.init(mode=Pin.IN, pull=Pin.PULL_UP)      
        self.tm1617_delay()  # Give the line a moment to stabilize
        
        for i in range(8):
            self._clk.value(0)
            self.tm1617_delay()  # TM1617 outputs data on the falling clock edge
            
            # Read the bit state
            bit = self._dio.value()
            if bit:
                byte_data |= (1 << i)
                
            self._clk.value(1)
            self.tm1617_delay()
            
        return byte_data        

    def read_buttons(self):
        """Reads the button matrix from the TM1617."""
        self._stb.value(0)       # Start communication
        self.tm1617_delay()
        
        self._write_byte(CMD_READ_KEY)  # Send the 'Read Keys' instruction
        
        # TM1617 returns up to 5 bytes of key matrix data depending on configuration.
        # For a simple test, we will read the first 2 bytes.
        key_byte1 = self.read_byte()
        key_byte2 = self.read_byte()
        key_byte3 = self.read_byte()
        key_byte4 = self.read_byte()
        key_byte5 = self.read_byte()
        
        self._stb.value(1)       # End communication
        return key_byte1, key_byte2, key_byte3, key_byte4, key_byte5

    def read_button(self, button):
        b1, b2, b3, b4, b5 = self.read_buttons()
        
        # Button 1 is pressed
        if b1 == 0b0 and b2 == 0b0 and b3 == 0b1 and b4 == 0b0 and b5 == 0b0:
            if button == 1:
                return True
            else:
                return False

        # Button 2 is pressed
        if b1 == 0b0 and b2 == 0b0 and b3 == 0b0 and b4 == 0b1 and b5 == 0b0:
            if button == 2:
                return True
            else:
                return False
            
        # Button 3 is pressed
        if b1 == 0b0 and b2 == 0b0 and b3 == 0b0 and b4 == 0b0 and b5 == 0b1:
            if button == 3:
                return True
            else:
                return False            
            

    def show_number(self, n):
        """
        Show an integer from -9 to 99.

        0..99  -> two digits taken from digit_patterns (e.g. "07", "42")
        -9..-1 -> minus sign in the tens digit, value in the ones digit

        Raises ValueError for anything outside -9..99.
        """
        n = int(n)
        if n < LED_MIN_NUMBER or n > LED_MAX_NUMBER:
            self.show_raw(_LED_R, _LED_E)
            return

        if n < 0:
            self.show_raw(digit_patterns[-n][0:2], _LED_MINUS)
        else:
            self._write_ram(digit_patterns[n])


