# Contributing

Everyone can contribute: code, documentation, a bug report, or a test on a board that you have.

## Test on real hardware

This helps the most. The drivers for the Raspberry Pi 3 and 5 have only been tested in an emulator. Open an issue, also when it
works, with:

- the board and its revision, and the version of the EEPROM on a Raspberry Pi 4 or 5
- the version of the firmware, and the options you built it with
- what happened, and the log of the serial port of a debug build: `scripts/firmware.sh build <board> debug`

Take passwords and keys out of the log first.

## Change something

1. Make a fork and a branch.
2. Make the change. [CLAUDE.md](CLAUDE.md) has the rules for the code; they are for people too.
3. Run the checks that fit the change. The [devcontainer](docs/boards.md#devcontainer) has the tools for them:

   ```sh
   task validate && tests/unit.sh
   scripts/firmware.sh build <board> && tests/files.sh <board>
   scripts/firmware.sh build-emulator && tests/netboot.sh && tests/secureboot.sh && tests/tpm.sh
   ```

4. Open a pull request. Say what it does, and on which boards you tested it.

Never commit keys: `keys/` is not in Git for that reason.

## Licence

Your contribution gets the [licence of this project](LICENSE), BSD-2-Clause-Patent. Only send what you made yourself or may pass
on under it, and no code from Linux, U-Boot or other GPL projects: see [Adding code](docs/licences.md#adding-code).
