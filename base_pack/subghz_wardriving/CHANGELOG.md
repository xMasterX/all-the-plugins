## 0.3

New screens, made with [Ink](https://github.com/DarkFlippers/flipper-ink). The scanning screen keeps its look and its meter.

- The app says what GPS is doing and what is wrong with it: on the start menu, in the list, in `Geo` and on a new `GPS` screen (Right in the start menu, or `Config` > `GPS`). Its settings moved there from `Radio Settings` and work at once. If the data of a module cannot be read, `Next baud` tries the next speed.
- The list shows the serial number of each remote, as the Sub-GHz app does, and how far away you heard it.
- `Geo` shows the distance and the direction to where you heard a signal, and points there.
- Hold Right to delete a signal from the list: it is deleted when the bar is full.
- When you leave `Read`, OK saves all signals, and holding Right leaves without saving. If everything is saved already, the app does not ask.
- Up and Down go through the signals while one is open.
- The list shows when a signal was ignored or could not be autosaved.

Fixed:

- Saving a signal closed `Read` and lost the rest of the list.
- While a signal was open, a new one could take its place, so `Send`, `Save` and `Geo` used the wrong signal.
- Holding OK in the list sent only a few repeats, and with hopping possibly on the wrong frequency.
- The app went on sending after you left the screen with OK still held.
- Autosave called a signal saved before it was written, so a full or missing SD card went unnoticed. A failed save could also leave half a file.
- A repeat without a position erased the known one ("Remove Duplicates" on).
- Holding Back in `Read` left it without asking about unsaved signals.
- The repeater could not be turned on in `Config` once there were signals in the list.
- A wrong GPS baud rate stopped GPS until the app was restarted, and could crash it.
- The LED turned green as soon as there were satellites, without a position. Green now means that signals get one.
- `Geo` said "0.00m" without a position, named wrong directions far from the equator, and dropped good positions if the clock of the Flipper was a few seconds off.

## 0.2

- One `Ignore List` option in place of the five "Ignore ..." options. It uses the list from the Sub-GHz app (`Sub-GHz` > `Ignore List`), which can hold any protocol. It is off by default, and the old options are not carried over.
- An ignored signal no longer comes back as `BinRAW` when Bin RAW is on, and the repeater no longer sends it.
- Fixed: sending from or receiving into a nearly full list could reboot the Flipper.
- Fixed: with "Delete old signals" on, a signal that did not fit was lost without a warning.
- Fixed: after a full list, the LED could stay dark in `Read` until a signal came in.
- Fixed: after a rename, holding Back on the "Saved" message and pressing OK again could save a wrong signal or reboot the Flipper.
- Sending from a signal's screen deletes only as many old signals as it needs, and none if sending is blocked on that frequency ("Delete old signals" on).
- If a send with a long OK or by the repeater fails, the Flipper now vibrates and lights up red. It used to do nothing.
- Needs firmware with API 88.44 or newer.
