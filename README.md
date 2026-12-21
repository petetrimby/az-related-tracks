<img src="icon.png" width="88" alt="Related Tracks icon" align="right">

# Related Tracks v0.4.0 Beta for XDJ-AZ

Rediscover tracks in your USB library while you mix. Related Tracks follows the playing MASTER deck and creates a virtual playlist you can browse and load from directly on the AZ. Your TAG LIST stays free for your own picks.

**My Tags are optional. Consistent tagging helps the mod understand which tracks belong together in your sets.** A compatible key and tempo can put a funky house track and a progressive house track in the same shortlist. Your Genre tags help distinguish them. Components describe what you hear, and Situation describes when you would play it.

## Installation

**Beta for testing outside a live set.** Back up your USB first. Use an XDJ-AZ running AZ Mods with a Device Library Plus export. Keep Playlist Editing off. The mod uses firmware-specific hooks and temporary SQLite views. It does not save a playlist in rekordbox.

Once the beta is public, add `petetrimby/az-related-tracks` under **MOD MENU → Community Mods → Repositories → Add**. Open **Browse**, choose **Related Tracks** by **PeteTrimby** and install. Only reload when playback and recording have stopped and decks are unloaded.

For a manual installation, extract the release `.azmod` into `MODS/community-mods/related-tracks/` on the USB. The manifest and `related-tracks.so` go directly in that folder. Set `community-mods.related-tracks = on` in `MODS/azmods.cfg`. Start the AZ with the USB connected. Under **Community Mods → Installed**, approve the build and select **Reload now** when safe.

To stop using it, disable Related Tracks under Installed and restart outside a set. To roll back, restore the previous mod folder and backed-up configuration on your USB before starting the AZ.


The community mod ID is `related-tracks`. Matching Tracks and its companion app are optional. The mod can read saved pairings directly from an exported library.

If upgrading a private build, record your settings and disable the old `smart-tag` mod before installing. Restart the AZ with only one version enabled. The two IDs use separate settings and must not run together. Keep your old package and configuration for rollback.

## Try it with your library

1. Use a rekordbox Device Library Plus USB export with analysed BPM and key. Keep Playlist Editing off during the beta.
2. Open the USB in SOURCE and play a track as MASTER. Give the library a moment to initialise, then open **PLAYLIST → Related Tracks** on that USB.
3. Open **MOD MENU → Related Tracks Library Info** to check how much of the library has usable BPM, key, genre and My Tag data. If coverage looks low, check the exported tag names before retagging tracks.

The playlist holds up to 5, 10, 15 or 20 tracks. Each USB keeps its own list. When MASTER moves to another USB, the first USB retains its last recommendations. If both indexed libraries have the same track ID and title, the mod waits for an unambiguous MASTER.

## Getting more from My Tags

Start with one favourite playlist. Tag both the tracks you mix from and the tracks you might play next, then export again. You can use just one of these groups.

| My Tag group | What to add | What it changes |
|---|---|---|
| **Genre** | Your own labels, such as Funky House, Vocal House or Progressive House | Shared tags help rank stylistically similar tracks. The standard Genre field is a fallback when either track lacks Genre My Tags. |
| **Components** | Musical details such as Piano, Strings, Drums or Vocal | Shared musical details can improve a match. With Avoid vocal clashes enabled, the mod skips automatic suggestions tagged as vocal when the MASTER is also tagged as vocal. |
| **Situation** | Chilled Afternoon, Starter, Build Up, Peak Time, Finisher or Finishers | These recognised labels guide set progression. Build favours the next stage, Wind Down favours the previous stage and Finish prioritises finishers. |

Use the group names above. Capitalisation is flexible. Genre and Components support your own labels. For vocal detection use Vocal, Vocals, Acapella, Acappella, A Cappella or A Capella. The mod reads tags rather than analysing the audio for vocals. Custom Situation labels do not affect progression. Up to 64 tags per group are recognised.

Without My Tags, automatic recommendations lean more heavily on tempo and harmonic compatibility. Artist variety and duplicate filtering still work. No energy ratings or special inclusion tags are required.

## Saved matches come first

Previously saved matching tracks take the first places within your chosen total. With a limit of 10 and three eligible saved matches, you can get up to seven automatic suggestions. Saved matches can fall outside the automatic BPM, key and vocal filters. Loaded tracks, duplicate recordings and the optional played-track exclusion still apply.

Related Tracks reads existing matches when it indexes the library. It works independently of the Set Matching Tracks mod and its companion app. This beta does not promise that matches created during a session appear immediately.

## Beta limits

- Test outside a live set. Keep Playlist Editing off and avoid editing or syncing an active USB.
- USB1 and USB2 are supported, with 1–20,000 tracks per library. Cloud Library is outside this beta.
- An existing playlist named Related Tracks or reserved playlist ID 900001 prevents the virtual playlist from appearing. Check Library Info for details.
- The build targets firmware identifier `ep147-9e9454e357389ece`. Tested on AZ Mods 1.2.9. The manifest declares 1.2.3 as the minimum. Earlier core versions have not been tested here.


## Default settings

The first installation requests 20 recommendations within ±3% BPM, Compatible harmonic matching, Original Key, Medium key and artist variety, Balanced genre matching and Automatic set progression. Avoid vocal clashes and Exclude played tracks are on. Natural Pitch is intended for beatmatching with Master Tempo off and without key shifting. Neither mode changes your audio.

## If mods are missing on first startup

During one hardware test, several mods were missing before Related Tracks was enabled. They reappeared after a full restart. The cause is unknown. If it happens, note which mods are missing, which USB was connected at startup and whether Installed lists the mod. After playback and recording have stopped, restart with the mod USB connected. A normal MOD MENU reload does not recopy mods from USB.

## Feedback

When reporting a problem, include your AZ firmware and AZ Mods versions, USB port, approximate library size, metadata coverage from Library Info, and what you did just before it happened. For feedback on suggestions, mention whether the track was a saved match and which progression and key settings you used.


[Report a problem](https://github.com/petetrimby/az-related-tracks/issues) · [Build and test](BUILD.md) · [Release notes](RELEASE.md) · [GPL-3.0-only](LICENSE)

Independent community project built using the [AZ Mods SDK](https://github.com/Kyle-Hosman/az-mods-sdk).
