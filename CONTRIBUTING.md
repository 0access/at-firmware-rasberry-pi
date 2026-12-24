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
2. Look in the [use cases](docs/use-cases.md) and [decisions](docs/decisions.md) what your change belongs to. Something new gets a use case
   with a test.
3. Make the change. [AGENTS.md](AGENTS.md) has the rules for the code; they are for people too.
4. Does a part, a connection or a flow change? Then change the [architecture](docs/architecture.md#change-it) too.
5. Run the checks that fit the change. The [devcontainer](docs/boards.md#devcontainer) has the tools for them:

   ```sh
   task validate && tests/unit.sh
   scripts/firmware.sh build <board> && tests/files.sh <board>
   scripts/firmware.sh build-emulator && tests/netboot.sh && tests/secureboot.sh && tests/tpm.sh
   tests/logo.sh
   ```

6. Open a pull request with a title as below. Say what it does, and on which boards you tested it.

## Names

| What | How | Example |
| --- | --- | --- |
| branch | `<type>/<what>`, lower case, words with `-` | `feat/emmc-of-the-cm5` |
| title of the pull request | [Conventional Commits](https://www.conventionalcommits.org): `<type>(<scope>): <what>`, at most 72 characters; `!` after the type for a change that breaks something | `feat(rpi5): eMMC of the CM5` |

Types: `feat` (new), `fix`, `docs`, `test`, `ci`, `build`, `refactor`, `perf`, `chore`, `revert`. The scope is optional: a board
(`rpi4`), or a part (`tpm`, `netboot`). `feature/` works for a branch too, but use `feat/`. `tests/names.sh <branch> <title>`
checks both, and GitHub Actions does the same on every pull request.

## Rules of main

`main` is protected by `.github/rulesets/protect-main.json` (ADR-19):

- only through a pull request, never a direct push, force push or deletion
- one approving review by someone else than who pushed last; a new push asks for a new review, and every comment has to be resolved
- all checks of GitHub Actions pass, on a branch that is up to date with `main`
- squash merge only: the title of the pull request becomes the one signed commit on `main`, and a release (`docs/versions.md`)

Repository admins may merge their own pull request without a review. On GitHub that also skips the checks, so wait until they pass.

`.github/rulesets/protect-release-tags.json` lets only GitHub Actions make a tag `yyyy.mm.index`. Nobody can change or move one.
Admins can delete a wrong one.

Never commit keys: `keys/` is not in Git for that reason.

## Licence

Your contribution gets the [licence of this project](LICENSE), BSD-2-Clause-Patent. Only send what you made yourself or may pass
on under it, and no code from Linux, U-Boot or other GPL projects: see [Adding code](docs/licences.md#adding-code).
