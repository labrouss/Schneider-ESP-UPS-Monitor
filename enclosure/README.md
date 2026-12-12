# Enclosure: ESP32-C3 (ESPC3-12) + RS-485 module

Body 74 × 60 × 26 mm (94 mm wide including the mounting tabs).

| File | Print |
|---|---|
| `ups_monitor_base.stl` | Open side up, no supports |
| `ups_monitor_lid.stl` | Flat side on the bed, no supports |
| `ups_monitor_plate.stl` | Both parts on one plate |

## Bambu Studio settings
- **Material:** PETG or ASA. UPS cabinets run warm and PLA can soften near 55 °C.
- **Layer height:** 0.2 mm. **Walls:** 3. **Infill:** 15–20 %.
- **LED window:** print the lid in white or natural PETG. The LEDs show through the 0.6 mm window above the RS-485 module's RXD/TXD LEDs.

## Features
- **USB-C cutout** (14 × 8 mm) in the end wall, lined up with the ESP's connector.
- **U-shaped cable slot** for the UPS RS-485 cable at the other end. A tongue on the lid closes it down to an 8 mm hole, so the lid fits only one way round.
- **Floor slots for a zip tie** next to the cable entry, for strain relief.
- **4 pockets for 10 × 2 mm neodymium magnets** under the base. Glue them in, and the case sticks to the steel UPS cabinet.
- **Mounting tabs** with slots for screws or zip ties.
- **Vents** in the side walls and in the lid above the ESP.
- **Board seating:** the ESP rests on end blocks with free space underneath for the soldered wires; an end stop holds it against the USB wall. The RS-485 module sits on a perimeter ledge, with its screw terminal facing the cable slot.
- **JST clearance:** 15 mm of free space past the RS-485 module's TTL end, for the white JST plug and the cable's U-turn.
- **Friction-fit lid:** 0.25 mm lip clearance. Adjust `LID_FIT` if it's too tight or too loose on your printer.

## Fitting
1. Slide the ESP in **USB-C first**, with its pin 4/5/3V3/GND edge facing the RS-485 module.
2. Drop the RS-485 module onto its ledge, **screw terminal toward the cable slot**.
3. Lay the 4-wire cable in the gap between the boards. About 7–8 cm is enough; see *Internal cable* below.
4. Feed the UPS cable through the slot, tighten the terminal screws, and zip-tie the cable through the floor slots.
5. Press the lid on.

## Adjusting
Edit the numbers at the top of `enclosure.py` and run:
```bash
pip install manifold3d trimesh numpy
python3 enclosure.py
```
Board sizes were measured from ruler photos: ESP about 24 × 40.7 mm PCB plus about 6 mm of antenna (47 mm total), RS-485 module about 23 × 53 mm.
To fine-tune with calipers, these parameters matter most:
- `ESP_L`, `ESP_W`, `RS_L`, `RS_W` (board sizes)
- `USB_FROM_PCB_TOP` (height of the USB-C centre above the PCB)
- `RS_LED_FROM_JST_END` (LED position on the RS-485 module)

## Internal cable (ESP ↔ RS-485)
The run from ESP pins 4/5/3V3/GND to the JST plug is about 3 cm in a straight line, or about 5 cm with bends. The stock 9 cm cable fits as it is: the extra loops in the 15 mm space past the JST plug. No need to cut it.
Put a dab of hot glue (or a strip of Kapton) over the four solder joints on the ESP as strain relief. A wire pulled sideways can lift a pad.
