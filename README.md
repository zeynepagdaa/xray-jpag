# JPEG Metadata & Segment Parser in C

A lightweight, zero-dependency command-line tool written in pure C to inspect, extract, and display structural segments and metadata from JPEG images at the byte level.

---

## Overview

JPEG files are organized into structured blocks known as **markers** and **segments** (prefixed by `0xFF`). This parser traverses the raw binary stream of a JPEG file to map out its internal segments and decode standard metadata payloads embedded by cameras and editing tools.

---

## Features

- **Segment Mapping:**
  - Identifies and tracks markers: `SOI`, `APP0 (JFIF)`, `APP1 (EXIF/XMP)`, `APP2 (ICC)`, `APP13 (IPTC)`, `COM`, `DQT`, `SOF0/SOF2`, `DHT`, `SOS`, and `EOI`.
  - Calculates file offset (hexadecimal) and payload length for each segment.
- **Basic Image Geometry:**
  - Extracts image dimensions (`Width` x `Height`) directly from the Start of Frame (`SOF0` / `SOF2`) marker.
  - Extracts JFIF resolution density and units (`dpi` / `dpcm`).
- **EXIF Decoding (TIFF Structure):**
  - Handles both Big-Endian (`MM`) and Little-Endian (`II`) byte orders.
  - Camera details: Camera Make, Model, Software, Modify Date, Date Taken.
  - Exposure & Lens parameters: ISO, Exposure Time, F-Number, Focal Length (parsing rational values).
- **Adobe XMP & IPTC Support:**
  - Parses basic XMP metadata tags (`CreatorTool`, `MetadataDate`, `Label`).
  - Decodes IPTC-NAA blocks (Dataset `2:25` Keywords / `2:05` Object Name) embedded inside Photoshop APP13 segments.
- **Color Profile & Comments:**
  - Detects embedded ICC Profile segments (`APP2`).
  - Reads JPEG comment (`COM`) text blocks.

---

## Output Example

Running the parser against an image produces a clean report:

```text
File: sample.jpg

[Segments]
Marker               Offset       Length    
---------------------------------------------
SOI                  0x00000000   N/A
APP0 (JFIF)          0x00000002   16
APP1 (EXIF/XMP)      0x00000014   3450
DQT                  0x00000D90   132
SOF0 (Baseline)      0x00000E16   17
DHT                  0x00000E29   418
SOS                  0x00000FCD   N/A

[Basic JPEG Info]
Width             : 1920
Height            : 1080
JFIF X Density    : 72
JFIF Y Density    : 72
Density Unit      : dots per inch

[EXIF]
Camera Make       : Canon
Camera Model      : Canon EOS 80D
Date Taken        : 2023:08:15 14:22:10
ISO               : 100
Exposure Time     : 1/250
F Number          : 5,6
Focal Length      : 50 mm

[XMP]
Creator Tool      : Adobe Photoshop Lightroom
Metadata Date     : 2023-08-16T10:15:30
Label             : Not Available

[IPTC]
Keyword/Title     : Landscape, Nature

[Comment]
Text              : Optimized with ImageMagick

[ICC]
ICC Profile       : Present
