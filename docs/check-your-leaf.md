# Does your Leaf have the same box?

Our board is designed for one car: a **2015 Leaf from North America**. We would like to know which other Leafs have the same telematics
box (TCU) and the same plugs. A few facts and photos are enough.

## First, stay safe

- Park, switch the car **off**, and only look and take photos.
- **Do not cut, unplug, open, probe or power anything.** An unplugged box can make the car store fault codes.
- If you cannot see the box without taking the car apart, stop there. Your model year and region are still useful.
- Is your box already out of the car? Even better: photograph it as it is, without opening it.

**Where is the box?** `[TBD]`: our documents do not describe its place in the car yet. If you know it for your car, please tell us.

## What to look for

**The label.** Ours has:

| Item | On our 2015 box |
|---|---|
| Type | `GNOV1N`, made by Continental |
| Label number | `ADN1B5048BA00`, "DCM EV BCR CAN" |
| Hardware / software | 95048 / 06.42R |

**The three connectors**, side by side on one edge of the box. M67, M68 and M113 are the names in Nissan's service manual; they may
not be written on the parts.

| Name | Use | What ours looks like | Marking on the box side |
|---|---|---|---|
| **M68** | USB to the navigation unit | Gray, 17 terminals in the manual | `GT17HN-16DP` |
| **M67** | Power and CAN bus | White, 40 terminals, the widest (about 48 mm) | `GT25-40DP-2.2H` |
| **M113** | Telephone antenna | One antenna cable | `GT16C-1P-H` |

The markings may be hidden while the plugs are in. Leave them in: the shape, the color and the number of wires already help.

## Before you post: hide the identifiers

The label also shows the **IMEI and the serial number**. Cover them, and any barcode or QR code, with paper or tape **before** taking the photo.
Hide the SIM card number and your VIN too. Photos can also contain your location: remove it, or post a screenshot of the photo.

## What to send

Open an [issue](https://github.com/mguaylam/Chlorophyll/issues) with what you have. Blanks are fine:

```
Model year:
Country or region where the car was sold:
Trim, and navigation unit (yes / no):
Box type and label number (no IMEI, no serial number):
Same three connectors as above? (yes / no / not sure)
Box still in the car, or already removed?
Photos: label with identifiers hidden, M67, M68, M113
```

**A match is a good sign, not proof.** The same plug can carry other signals on another model year. Do not connect anything because it looks the
same. What we know about our car: [leaf-2015.md](leaf-2015.md), [pinout.md](pinout.md).
