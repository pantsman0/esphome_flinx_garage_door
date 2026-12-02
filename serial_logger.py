import serial, datetime, sys

# Configure the serial port (replace 'COM3' with your port)
ser = serial.Serial('/dev/ttyUSB0', 115200, timeout=1)

with open(sys.argv[1], "a") as file:
    print("Logging started. Press Ctrl+C to stop.")
    try:
        while True:
            if ser.in_waiting:
                line = ser.readline().decode('utf-8', errors='ignore')
                if line: # Only log if there's actual data
                    log_entry = f"[{datetime.datetime.now().strftime('%Y-%m-%d %H:%M:%S.%f')}] {line}\n"
                    print(log_entry, end="")
                    file.write(log_entry)

    except KeyboardInterrupt:
        print("\nLogging stopped.")
        ser.close()
