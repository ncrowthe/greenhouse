import time

from tm1617 import TM1617LED


def test_countdown(display):
    """Count down from 50 to -10 (inclusive)."""
    for n in range(50, -11, -1):
        try:
            display.show_number(n)
            print("Displaying", n)
        except ValueError as e:
            # Display only supports -9..99; it shows "Er" before raising.
            print("Cannot display", n, "-", e)
        time.sleep(0.2)


def test_button_leds(display):
    """Light each pushbutton LED in turn, then all together, then off."""
    display.clear()
    display.show_number(88)
    
    display.set_button_1_led(True)
    time.sleep(0.5)    
    display.set_button_2_led(True)
    time.sleep(0.5)    
    display.set_button_3_led(True)
    
    time.sleep(0.5)
    display.set_button_3_led(False)
    time.sleep(0.5)    
    display.set_button_2_led(False)
    time.sleep(0.5)    
    display.set_button_1_led(False)
    
    #for button in (1, 2, 3, 4, 5, 6):
    #    print("Button LED", button, "on")
    #    display.set_button_led(button, True)
    #    time.sleep(1)
    #    display.set_button_led(button, False)
    #print("All button LEDs on")
    #for button in (1, 2, 3, 4, 5, 6):
    #    display.set_button_led(button, True)
    #time.sleep(1.5)
    #print("All button LEDs off")
    #for button in (1, 2, 3, 4, 5, 6):
    #    display.set_button_led(button, False)
    #time.sleep(0.5)


def scan_ram_bits(display, first_byte=13, last_byte=13, delay=0.7):
    """
    Diagnostic: turn on one display-RAM bit at a time and print which one.

    Watch the board. When a pushbutton LED lights, note the printed
    "byte N bit M" and update _LED_BUTTON_RAM_INDEX (N) and
    _LED_BUTTON_BITS (1 << M) in tm1617.py.

    Bytes 0-3 are the two digits and are skipped by default.
    """
    display.clear()
    for byte in range(first_byte, last_byte + 1):
        for bit in range(1):
            display.clear()
            display._ram[byte] = 1 << bit
            display._write_ram([])
            print("byte", byte, "bit", bit, "(value", hex(1 << bit) + ")")
            time.sleep(delay)
    display.clear()


def test_read_buttons(display, seconds=15, poll=0.5):
    """
    Poll the pushbuttons and print the states whenever they change.

    Also prints the 5 raw key bytes on a change. Press each button in turn:
    if the wrong button (or none) is reported, find which bit changes in the
    raw bytes and update _BUTTON_KEY_MAP in tm1617.py.
    """
    print("Press the buttons for", seconds, "seconds...")
    last = None
    end = time.ticks_add(time.ticks_ms(), int(seconds * 1000))
    while time.ticks_diff(end, time.ticks_ms()) > 0:
        state = display.read_button(1)
        if state == True:
            print("button 1")
            
        state = display.read_button(2)
        if state == True:
            print("button 2")
            
        state = display.read_button(3)
        if state == True:
            print("button 3")            
            
        time.sleep(poll)


def main():
    display = TM1617LED(stb_pin=0, clk_pin=1, dio_pin=2)

    test_countdown(display)
    test_button_leds(display)
    test_read_buttons(display)
    #scan_ram_bits(display)


if __name__ == "__main__":
    main()
