# Build Related Tracks

Use Python 3, Git and Docker, with a C compiler and SQLite development headers for host tests. Run these commands in the repository root. The SDK revision is the one used for the hardware candidate.

```sh
git clone https://github.com/Kyle-Hosman/az-mods-sdk.git .azmod-sdk
git -C .azmod-sdk checkout --detach b7e93031af1f80845ca5fb6872c3eb97fa97dd21
AZ_SDK="$PWD/.azmod-sdk" bash check.sh
.azmod-sdk/tools/azmod-pack image
.azmod-sdk/tools/azmod-pack build .
.azmod-sdk/tools/azmod-pack package . --github petetrimby/az-related-tracks --tag v0.4.0
.azmod-sdk/tools/azmod-pack repo check azmods-repo.json
```

The default target is physical hardware. To compile for AZ-EMU inside the SDK toolchain, use `make EMULATOR=1 OUT=out-emu` with the SDK include path set. Keep that binary separate. Never package emulator output for the deck.

The host suite uses synthetic data and temporary databases. It tests playlist isolation, unsupported libraries, merging saved matches, settings and the SQLite callback with and without a simulated pairing mod. It does not run the firmware. A hardware build must be tested separately.

## Maintainer checks

Compare the generated package size and SHA-256 with the entry in `azmods-repo.json`. If they differ, investigate before release. Attach the hardware package and versioned PNG to the GitHub release with the matching tag. Once public, run `.azmod-sdk/tools/azmod-pack repo check petetrimby/az-related-tracks --download` and test installation from Browse before announcing it.

The mod claims a firmware-specific hook and reads process memory to locate MASTER and the playlist refresh handler. It registers temporary database views and can send a selection recovery tap on recognised single-library layouts. Review these integration points against the SDK guidelines before adding firmware support. Never broaden the firmware allowlist on the strength of a successful build alone.
