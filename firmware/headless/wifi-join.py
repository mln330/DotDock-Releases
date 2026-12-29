"""Send a runtime-only Wi-Fi station setup command over the chosen USB serial port.
Never stores or prints credentials. Choose the port after verifying the intended spare board.
Requires pyserial (installed with esptool). No flash or network actions besides station join.
"""
import argparse, getpass
import serial
p=argparse.ArgumentParser()
p.add_argument('port')
p.add_argument('--disconnect',action='store_true')
a=p.parse_args()
if a.disconnect:
    command=b'DISCONNECT\n'
else:
    ssid=input('Wi-Fi SSID: ').encode('utf-8')
    password=getpass.getpass('Wi-Fi password (not recorded): ').encode('utf-8')
    if not 1<=len(ssid)<=32 or not 8<=len(password)<=63:
        raise SystemExit('Invalid WPA2 SSID/password length.')
    command=b'STA '+ssid.hex().encode()+b' '+password.hex().encode()+b'\n'
port=serial.Serial(port=None,baudrate=115200,timeout=2,dsrdtr=False,rtscts=False)
port.dtr=False;port.rts=False;port.port=a.port
port.open()
try:
    port.write(command);port.flush()
finally:
    port.close()
print('Command sent. Check the ESP32 serial log for station status.')
