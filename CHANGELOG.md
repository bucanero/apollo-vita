# Changelog

All notable changes to the `apollo-vita` project will be documented in this file. This project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]()

## [v2.5.0](https://github.com/bucanero/apollo-vita/releases/tag/v2.5.0) - 2026-12-25

### Added

* Apply cheat codes to saves inside Virtual Memory Cards (PS1 VMC, DC VMU)
  - New `Apply Changes` command for VMC saves
  - Hex edit save files directly on the memory card
  - Load `.savepatch` cheats for PS1 and DC saves
  - DC patches are matched by VMU file name through `dctitleid.txt`, so a single patch can cover a game's slot files and regional names
  - The DC VMS header CRC is updated automatically after a change
* Online Database: Dreamcast saves (`.VMI/VMS`), downloaded to the DC import folder
* Online Database and FTP backups: press `SELECT` to filter the list by platform (All, PSV, PSP, PS1, DC). The filter is remembered.
* Footer help shows the `SELECT` button on save lists
  - `SELECT` selects saves on the Trophies, USB, HDD and Virtual Memory Card lists, and filters the Online Database
* LAN Save Sharing (Network Tools): copy saves between Apollo apps on the same network (PS2, PS3, PS4, PSP, Vita and Dreamcast)
  - "LAN Save Sharing: Start host mode" shares this system's Vita and PSP saves, and the PS1 and DC saves in its virtual memory cards, with the other Apollo apps, and shows the host's IP address
  - "LAN Save Sharing: Connect to a host" finds the hosts on the network, and lists the host's Vita, PSP, PS1 and DC saves to download, like the Online Database
* External Saves source picker: new `Auto-detect` option (the default) in "External Saves Source"
  - When several devices have saves (`data/savegames/` on `ux0`, `uma0`, `imc0`, `xmc0`, `ur0`), External Saves asks which one to open; with one, it opens directly
  - Refresh (`SQUARE`) asks again, and the device in use is shown next to the save count (e.g. `12 Saves (uma0:)`)
  - Settings saved by earlier versions go back to `Auto-detect`
* Apollo Patch Engine v3.0.2
  - Fix BSD `xor()` and `set [var]:` writing values with their bytes reversed
  - Python: `int.from_bytes()` and `int.to_bytes()` support the `'big'` byte order, and `from_bytes()` reads values larger than 64 bits
  - Fix MicroPython slices with very large bounds, `int.to_bytes()` with length `0`, and `zlib` running out of memory on large data
  - Files that fail to write (e.g. a full drive) are reported as an error, instead of a success

### Changed

* Backup storage devices (`ux0`, `uma0`, `imc0`, `xmc0`) are offered on their own, instead of following "External Saves Source"
  - User Tools: one "Extract Archives", "Decompress .CSO to .ISO" and "Compress .ISO to .CSO" entry per device found
  - PS1 and DC Virtual Memory Cards: one "Import Saves to Virtual Card" entry per device found
  - Network Tools: the URL Downloader asks which device to download to
  - LAN host mode shares the saves on every device found

### Fixed

* PS1 and DC Virtual Memory Cards: saves couldn't be selected, so "Export selected Saves" exported nothing
* Memory card changes that fail to save now show an error, and are kept so leaving the save again retries
* Cheat codes meant for another save or region could still be selected and applied
* PS1 saves whose product code uses `P` instead of `-` (e.g. `SLPSP01234`) now match their patches
* Crash in the Hex editor when opening an empty file
* Centered text with button icons, such as the footer help, was shifted to the right
* PS1 Classics: the PS1 save patches are only offered on the memory card entries, where they apply
* FTP and Online Database URLs are shown on screen without the user name and password

### Misc

* Text is drawn from a single font texture (atlas), for faster screen updates
* Add missing translation strings (`Open`, `Filter`, `Apply Changes`, LAN Save Sharing, `Upload all Saves to FTP`, `Auto-detect`)

---

## [v2.4.0](https://github.com/bucanero/apollo-vita/releases/tag/v2.4.0) - 2026-10-17

### Added

* Manage Dreamcast Virtual Memory Card images (VMU)
  - Supports `.BIN` and external formats (`.DCM`, `.VMU`)
  - List, import, export, and delete DC saves inside VMU images
  - Import/Export - Supported formats: `.VMI/VMS`, `.DCI`
* Apollo Patch Engine v3.0.0
  - MGS Peace Walker decryption support for PSP saves.
  - Fletcher-16 and Fletcher-32 checksums.
  - New `[SW:]`, `[BSD:]`, `[LE:]` and `[BE:]` title prefixes, which can be combined.
  - Save Wizard lines inside BSD scripts.
  - Fix Several BSD byte-order bugs.
  - Fix MicroPython `struct.pack_into` bug on 32-bit targets.
  - Parser fixes for tabs and for unreadable `set pointer` arguments.

### Fixed

* Fixed minor PS1 memcard issues.
* Fixed a bug when reloading a virtual memcard after an update.

---

## [v2.3.2](https://github.com/bucanero/apollo-vita/releases/tag/v2.3.2) - 2026-04-26

### Added

* Bulk FTP upload support for Vita/PSP saves
  - Upload multiple saves to FTP server in a single operation
* Localization support
  - New languages: Chinese (Simplified), Chinese (Traditional), French, German, Korean
* Apollo Patch Engine v2.0.4
  - Add `des3_ecb`, `hmac_sha256` support
  - Fix `offzip` decompression bug

---

## [v2.3.0](https://github.com/bucanero/apollo-vita/releases/tag/v2.3.0) - 2026-02-22

### Added

* Apollo Patch Engine v2.0.2
* Add Python scripting support
  - Run custom Python scripts on the console (for save-game editing)
  - Add `apollo` module for Python scripts to interact with Apollo's features
* Add Hex Search option to Hex Editor
* Custom save compression support
  - The Legend of Heroes: Trails of Cold Steel II (PCSE00896)

---

## [v2.0.4](https://github.com/bucanero/apollo-vita/releases/tag/v2.0.4) - 2025-11-09

### Added

* Localization support
  - Auto-detect system language setting
  - Languages: English, Italian, Japanese, Portuguese, Russian, Spanish
* Show save details window for items in Online DB (`Triangle` button)

### Misc

* Updated Apollo Patch Engine to v1.4.0
  - Update custom mod tags
  - Support multiple mod options per line
  - Add AES CTR, Blowfish CBC encryption
  - Add DBZ Xenoverse 2 custom checksum

---

## [v2.0.0](https://github.com/bucanero/apollo-vita/releases/tag/v2.0.0) - 2025-05-10

### Added

* FTP Server support (Saves Cloud Backup)
  - Zip, Upload, and backup saves to a user-defined FTP server
  - List, Download, and restore saves from a user-defined FTP server
  - Backup PS1, PSP, and Vita saves
* Add support for additional storage locations (`imc0`, `xmc0`)
* Settings Menu:
  - Added `FTP Server URL` option
  - Added selector option (`FTP/Online DB`) for save-game downloads
  - Persistent `Debug log` option

### Fixed

* Fix `.PSV` header when exporting PS1 saves
* Fix save copy process to user storage (`ux0:user/`)

### Misc

* Updated Apollo Patch Engine to v1.3.0
  - Fix SW code skip search bug
  - Add `djb2` hash function
  - Add tag support for user-selected options on `.savepatch` files
    - E.g., `{ZZ}val=name;03E7=999 gold;...;270F=9999 gold{/ZZ}`
    - Support for SaveWizard and BSD codes with multiple options
* Updated cURL library to v8.9.1

---

## [v1.4.2](https://github.com/bucanero/apollo-vita/releases/tag/v1.4.2) - 2024-08-04

### Added

* Delete PSP saves
* Delete PS1 saves from VMC images
* Improve sorting saves by Type/Title ID
* Custom checksum support
  - InviZimals (UCES01241)

### Misc

* Updated Apollo Patch Engine to v1.1.0
  - Improve code parsing
  - Fix SW Code Type D issue with `CRLF` line breaks
  - Improve SW Code Type 3 (Subtype 3/7/B/F)
  - Improve SW Code Type 4 (Subtype 4/5/6/C/D/E)
  - Add AES CBC encryption command (`aes_cbc(key, iv)`)
  - Change `compress` and `decompress` command syntax
    + `decompress(offset, wbits)`
    + `compress(offset)`

---

## [v1.4.0](https://github.com/bucanero/apollo-vita/releases/tag/v1.4.0) - 2024-02-24

### Added

* Manage PS1 Virtual Memory Card images (VMC)
  - Supports `.VMP` and external formats (`.MCR`, `.VM1`, `.BIN`, `.VMC`, `.GME`, `.VGS`, `.SRM`, `.MCD`)
  - List, import, and export PS1 saves inside VMC images
  - Import - Supported formats: `.MCS`, `.PSV`, `.PSX`, `.PS1`, `.MCB`, `.PDA`
  - Export - Supported formats: `.MCS`, `.PSV`, `.PSX`
* Proper PSP save resigning using KIRK engine CMD5
  - Uses unique per-console Fuse ID
  - Fixes save ownership in games like Gran Turismo
* Added PSP FuseID dumper tool installer
* Save sort option by Type (Vita/PSP/PS1)
* Online DB: added PS1 saves listing

### Misc

* Updated Apollo Patch Engine to v0.7.0
  - Add `jenkins_oaat`, `lookup3_little2` hash functions
  - Add `camellia_ecb` encryption
  - Add RGG Studio decryption (PS4)
  - Add Dead Rising checksum

---

## [v1.2.8](https://github.com/bucanero/apollo-vita/releases/tag/v1.2.8) - 2023-11-12

### Added

* Auto-detect `X`/`O` button settings
* Compress `.ISO` files to `.CSO`
* Decompress `.CSO` files to `.ISO`
* Added Save-game Key database for PSP games
* New Vita cheat codes
  - Odin Sphere Leifthrasir (PCSE00899, PCSB00986)
* New PSP cheat codes
  - BlazBlue: Continuum Shift II (ULUS10579, ULES01526)
  - Persona (ULUS10432)
  - Monster Hunter Freedom Unite (ULES01213, ULUS10391)
  - Monster Hunter Portable 2nd G (ULJM05500)
* Custom decryption support
  - Patapon 3 (UCUS98751, UCES01421)
  - Monster Hunter Freedom Unite (ULES01213, ULUS10391)
  - Monster Hunter Portable 2nd G (ULJM05500)
  - Monster Hunter Portable 3rd (ULJM05800)
* New PSP copy-unlock patches
  - InviZimals: Shadow Zone (UCES01411, UCES01581, UCUS98760)
  - InviZimals: The Lost Tribes (UCES01525)
  - SOCOM: Fire Team Bravo 2 (UCUS98645)
* Custom checksum support
  - InviZimals: Shadow Zone (UCES01411, UCES01581, UCUS98760)
  - InviZimals: The Lost Tribes (UCES01525)
  - Monster Hunter Freedom Unite (ULES01213, ULUS10391)
  - Monster Hunter Portable 2nd G (ULJM05500)
  - Monster Hunter Portable 3rd (ULJM05800)

### Fixed

* Fixed PSP save-game Key dumper plugin installation

### Misc

* Network HTTP proxy settings support
* Updated [`apollo-lib`](https://github.com/bucanero/apollo-lib) Patch Engine to v0.6.0
  - Add host callbacks (username, wlan mac, psid, account id)
  - Add `murmu3_32`, `jhash` hash functions
  - Add Patapon 3 PSP decryption
  - Add MGS5 decryption (PS3/PS4)
  - Add Monster Hunter 2G/3rd PSP decryption
  - Add Castlevania:LoS checksum
  - Add Rockstar checksum
  - Fix SaveWizard Code Type C
  - Fix `right()` on little-endian platforms

---

## [v1.2.4](https://github.com/bucanero/apollo-vita/releases/tag/v1.2.4) - 2023-04-12

### Added

* Hex Editor for save-data files
* Improved internal Web Server (Online DB support)
* User-defined Online DB URL (`Settings`)
* Tool to install/disable PSP key dumper plugin (`User Tools`)

### Fixed

* Fixed bug when applying cheats to PSP save files
* Fixed possible freeze when using the on-screen keyboard

### Misc

* Updated Apollo patch engine v0.4.1
  * Skip search if the pattern was not found
  * Improve code types 9, B, D
  * Add value subtraction support (BSD)

---

## [v1.2.0](https://github.com/bucanero/apollo-vita/releases/tag/v1.2.0) - 2023-02-04

### Added

* Import Trophies from USB
* Network Tools
  * URL downloader tool (download http/https/ftp/ftps links)
  * Simple local Web Server (full access to console drives)
* Improve External storage selection (`uma0`, `imc0`, `ux0`)
* On-screen Keyboard (for text input)
* Save account owner details to `owners.xml`
* Support PSP keys dumped with SGKeyDumper v1.5+

### Fixed

* Fixed a bug when importing decrypted data files

---

## [v1.1.2](https://github.com/bucanero/apollo-vita/releases/tag/v1.1.2) - 2022-12-24

_dedicated to Leon ~ in loving memory (2009 - 2022)_ :heart:

### Added

* Export noNpDRM licenses to zRIF (`User Tools`)
* New save-game sorting options (`Settings`)
  * by Name, by Title ID
* Show Vita IP address when running Apollo's Web Server

### Misc

* Improved UI pad controls
* Download application data updates from `apollo-patches` repository

---

## [v1.1.0](https://github.com/bucanero/apollo-vita/releases/tag/v1.1.0) - 2022-10-23

### Added

* Support PSP save-game encryption `mode 3`
* Bulk management for PSP saves
* `VMP` PS1 memcard resigning
* Export `VMP` PS1 memcard to `MCR`
* Import `MCR` PS1 memcard to `VMP`
* Trophy Set data backup
  - Copy trophy folders to External storage
  - Export trophy files to `.zip`
* Online DB: new PSP saves for +300 games
* New PS Vita save patch codes
  - Metal Gear Solid 2 HD: custom encryption
  - Metal Gear Solid 3 HD: custom encryption
  - Resident Evil Revelations 2: unpack
* Custom checksum support
  - Metal Gear Solid 2 HD
  - Metal Gear Solid 3 HD
  - Resident Evil Revelations 2

### Patch Engine

* Updated Apollo patch engine v0.3.0
* Improve patch error handling
* Save Wizard / Game Genie
  * Improve SW code types 9, A
  * Add SW code types 3, 7, B, C, D
* BSD scripts
  * New commands: `copy`, `endian_swap`, `msgbox`
  * New custom hash: `force_crc32`, `mgspw_checksum`
  * Support initial value for `add/wadd/dwadd/wsub`
  * Fix `md5_xor` custom hash
  * Fix little-endian support for decrypters/hashes

---

## [v1.0.2](https://github.com/bucanero/apollo-vita/releases/tag/v1.0.2) - 2022-07-30

### Added

* Download Online DB saves to `ux0`
* New PSP cheat codes
  - BlazBlue: Calamity Trigger Portable
  - Criminal Girls
  - Summon Night 3
  - Summon Night 4
  - Genso Suikoden: Tsumugareshi Hyakunen no Toki
  - Grand Theft Auto: Vice City Stories
  - The 3rd Birthday
  - Goku Makai-Mura Kai
  - Growlanser IV: Over Reloaded
  - Samurai Dou 2 Portable
  - Grand Knights History
  - Kenka Bancho: Badass Rumble
  - Grand Theft Auto: Liberty City Stories
  - Grand Theft Auto: Chinatown Wars
* Custom checksum support
  - BlazBlue: Calamity Trigger Portable

### Fixed

* Fix PSP save copying to User Storage (`ux0:pspemu/`)
* Fix bug with "Raw Patch file" view
* Fix PSP cheat code values

---

## [v1.0.0](https://github.com/bucanero/apollo-vita/releases/tag/v1.0.0) - 2022-07-24

### Added

* PSP save-game management
  - Decryption/Encryption (**Game Key required**)
  - `PARAM.SFO` hashing
  - Cheat code patching
  - Backup/Restore/Export to .Zip
  - Built-in Web server support
* Added External Storage selection (Settings)
* New cheat codes
  - Rainbow Moon (USA)
  - Crazy Market (USA)
  - Dragon Ball Z: Battle of Z (USA)
  - Terraria (USA)
  - Mind 0 (USA)
  - Disgaea 4 - A Promise Revisited (USA)
  - Titan Attacks (USA)
  - Ultratron (USA)
  - Tales of Hearts R (USA)
  - Phantom Breaker: Battlegrounds (USA)
  - Senran Kagura: Shinovi Versus (USA)
  - Dead Nation (AUS)
  - Looney Tunes Galactic Sports (AUS)
  - Eiyuu Senki (JPN)
  - Gundam Breaker 3 (JPN)
  - Genkai Tokki: Moero Chronicle (ASN)
  - Mobile Suit Gundam Extreme Vs Force (ASN)
  - Digimon: Next Order (ASN)
  - BlazBlue: Continuum Shift Extend
  - Criminal Girls: Invite Only
  - BlazBlue: Chronophantasma Extend
  - Under Night In-Birth Exe:Late(st)
* Custom checksum support
  - BlazBlue: Continuum Shift Extend
  - BlazBlue: Chronophantasma Extend
* PSP cheat codes
  - R-TYPE Tactics II
  - Ys vs. Sora no Kiseki
  - Gundam Memories - Memories of Battle
  - Mobile Suit Gundam New Gillen's Ambition
  - Akiba's Trip
  - Mobile Suit Gundam AGE Cosmic Drive
  - Armored Core 3 Portable
  - Armored Core Last Raven Portable
  - Armored Core Silent Line Portable
  - Valhalla Knights 2 Battle Stance
  - ClaDun x2
  - The Legend of Heroes: Trails in the Sky
  - Crisis Core: FINAL FANTASY VII
  - Ace Combat X2 Joint Assault
  - The Legend of Heroes: Zero no Kiseki
  - Gundam Assault Survive
  - Another Century's Episode Portable
  - SD Gundam G GENERATION WORLD
  - Onechanbara SPECIAL
  - Valhalla Knights 2
  - Students of Round: The Eternal Legend
  - Ace Combat X Skies of Deception
  - Castlevania Dracula X Chronicles
  - Assassin's Creed Bloodline
  - Kingdom hearts Birth by sleep
  - R-TYPE Tactics
  - Ys: The Oath in Felghana
  - Ys VII

### Misc

* Changed background music
* Updated UI with proper storage names
* Updated networking code to `libcurl` with TLS 1.2 support

### Fixed

* Improved save-game detailed information
* Improved `Settings` menu
* Fixed "new version check" download

---

## [v0.8.0](https://github.com/bucanero/apollo-vita/releases/tag/v0.8.0) - 2022-06-25

First public release.
