# The engine

This is the `bfme` branch: a fork of GeneralsX that plays BFME II: Rise of the Witch-king with the Age of the Ring mod on macOS and Linux. The original Generals and Zero Hour games are not a target. These rules cover the code only. How the work is done is in `../../AGENTS.md`; if that file exists and isn't in your context, read it before you start.

## Finding your way

* Game code is split over two trees, `Core/` and `GeneralsMD/Code/`, and the same check often exists in both. Search both before you call a fix complete.
* Everything specific to a platform, graphics or audio stays in `Core/GameEngineDevice/` and `Core/Libraries/Source/Platform/`, behind SDL3. Game logic never asks which system it runs on, because it has to give the same result everywhere.
* The only build target is `z_generals`. Include paths match the exact case of the file name, because Linux checks it.
* Never edit `build/_deps/`. The next configure overwrites it.

## Keeping matches in sync

Two machines must calculate exactly the same game, or multiplayer and replays break. This applies to all code that can change game state:

* Use the `WWMath` functions instead of the C library for `sqrt`, `sin`, `cos`, `tan`, `acos`, `asin`, `atan`, `atan2`, `pow`, `ceil` and `floor`, and keep the values in `float`. Each system's own versions round differently.
* Guard a division whose divisor can be zero (`WWMath::Div_FixNaN`). Turning NaN into an integer gives different numbers on ARM and x86.
* Never loop over an unordered container when the order can affect the game.
* Keep `-ffp-contract=off` and never use fast math flags.
* Wrap audio callbacks and other outside code that can change the processor's rounding mode in `ScopedFPUGuard`.
* Logic never reads anything back from rendering, audio or the clock.

## Changing code

* Fix the cause, not the symptom. No empty stubs, no swallowed errors, no code commented out.
* Follow the style of the surrounding code. Don't add signed or dated change comments; git already records who changed what and why.
* For messages that must appear in a release build, use `fprintf(stderr, ...)` and flush, since `DEBUG_LOG` is compiled out.
* Commit messages follow Conventional Commits, for example `fix(input): ...`, and the body says why.
