from machine import Pin, I2C
from machine_i2c_lcd import I2cLcd

"""
This class initializes the LCD display and provides methods showData and showError which are responsible for displaying data on the LCD screen.
"""

class Lcd(object):  
    
    #  display mode
    screen = 0
            
    def __init__(self):
        
        #  I2C Settings
        I2C_FREQ = 5000 #400000
        I2C_PORT = 1
        I2C_SDA = 2
        I2C_SCL = 3
    
        # setup the I2C communication for the LCD display
        self.bus = I2C(I2C_PORT, scl=Pin(I2C_SCL), sda=Pin(I2C_SDA), freq=I2C_FREQ)
                                                      
        scan = self.bus.scan()
        print("I2c LED scan: ", scan)
        
        addr = self.bus.scan()[0]
        print("I2c LED addr: ", addr)

        self.lcd = I2cLcd(self.bus, addr, 2, 16)
        
        self.lcd.putstr("Hello RPi Pico!\n")
        
    def showData(self, text):               
        # Display text on the LCD screen                 
        self.lcd.clear()
        self.lcd.putstr(text)      
                                
                 
    def showError(self, code, message):
        self.lcd.clear()
        self.lcd.putstr("Error: " + str(code))
        self.lcd.putstr("\n")
        self.lcd.putstr(message)
        
if __name__ == '__main__':
    
    lcd = Lcd()
    lcd.showData("Hello World!")
