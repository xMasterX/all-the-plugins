## 0.2

- One `Ignore List` option in place of the five "Ignore ..." options. It uses the list from the Sub-GHz app (`Sub-GHz` > `Ignore List`), which can hold any protocol. It is off by default, and the old options are not carried over.
- An ignored signal no longer comes back as `BinRAW` when Bin RAW is on, and the repeater no longer sends it.
- Fixed: sending from a nearly full list could reboot the Flipper.
- "Delete old signals" deletes only as many signals as the send needs, and none on a blocked frequency.
- A send with a long OK or by the repeater that fails now gives an error signal. Nothing happened before.
- Needs firmware with API 88.44 or newer.
