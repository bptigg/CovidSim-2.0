# The .cvsn scenario format, version 2

A binary file holding a town, its people and a disease. `Scenario.cpp` reads and writes it for both the editor and the
simulation. Version 1 was the text format of the first CovidSim, which this version recognises but cannot open.

Whole numbers are unsigned with the lowest byte first (`u8`, `u16`, `u32`). `real` is a 64-bit IEEE 754 number, also
lowest byte first. `text` is a `u16` length in bytes, then that many bytes of UTF-8.

## Header, 16 bytes

| Offset | Type | Contents |
| --- | --- | --- |
| 0 | 4 bytes | `CVSN` |
| 4 | u16 | Format version, 2 |
| 6 | u16 | Spare, 0 |
| 8 | u32 | Number of bytes after the header |
| 12 | u32 | CRC-32 of the whole file, counting these four bytes as zeros |

## Sections

The rest of the file is a list of sections: a 4-letter tag, a `u32` length, then that many bytes. A program skips any tag
it does not know, and uses the default values for any section that is missing.

| Tag | Contents |
| --- | --- |
| `INFO` | text name, u32 people, u32 days, u32 grid size |
| `DISE` | text name, real infection radius, real infection chance, u32 shortest latent time, u32 longest latent time, u32 mean infectious time, u32 its standard deviation, u32 immunity time, real chance of losing immunity |
| `DATA` | text population pyramid, text ethnicity distribution, text adult medical data, text child medical data |
| `BLDG` | u32 count, then for each building: u8 type, u8 size, u32 x, u32 y, u32 staff, u32 capacity, u16 opens, u16 closes |
| `STOP` | u32 count, then for each station: u8 number of transport types, that many u8 types, u32 x, u32 y, u32 staff, u32 capacity |
| `LINE` | u32 count, then for each line: text name, u8 transport type, u8 red, u8 green, u8 blue, u8 loop, u32 number of stops, that many u32 positions in the station list |

Times are in minutes. The numbers for each building, size and transport type are listed in `Scenario.h`.

## Changing the format

- A new kind of information goes in a new section. Older programs will skip it.
- Any change to an existing section needs a higher format version, and code to go on reading the old one.
- Building and transport types may be added at the end of their lists, but never renumbered.
