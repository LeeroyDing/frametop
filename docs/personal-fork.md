# Personal fork: view-only Macs, slow-hands alert, Mac builds, and small fixes

The `personal` branch is based on upstream `experimental` tag `v0.3.0-exp.33` (`e1e6a5e0`). Upstream remains [Frametop/frametop](https://github.com/Frametop/frametop); this fork is [LeeroyDing/frametop, branch `personal`](https://github.com/LeeroyDing/frametop/tree/personal).

Features this fork used to carry that upstream now maintains (dropped from the fork diff):

- Visible recenter countdown, geometry-only reset, and controls guide ([PR #67](https://github.com/Frametop/frametop/pull/67))
- KWin 6.6 nested output scaling and layout-scale preservation ([PR #86](https://github.com/Frametop/frametop/pull/86))
- Apple High Performance Screen Sharing backend (`ft-appless`, `ft-apple-vdisplay.swift`, `kb_layout`, `keymap`, 32:9 ultra-wide, H.264 bottom-row crop, and sleep/wake auto-reconnect; [PR #109](https://github.com/Frametop/frametop/pull/109))
- Per-route `direct`/`network` stream settings and automatic direct switchover, including the Remote Displays UI ([PR #112](https://github.com/Frametop/frametop/pull/112))
- Local hand profile with confirmed-click pinch learning and second-wearer guard ([PR #113](https://github.com/Frametop/frametop/pull/113)). Upstream made it opt-in: set `HANDS_PROFILE=1` in `~/.config/frametop.conf` to keep using it.
- 4096-bit RFC 5054 prime in Apple SRP sign-in ([PR #114](https://github.com/Frametop/frametop/pull/114))
- Stopping `camd` and `hands` around the `XRService` restart in `handsrate.py` ([PR #115](https://github.com/Frametop/frametop/pull/115))

## Carried fork features

### `view_only` for Apple Screen Sharing displays

Fork-only: left out of upstream PR #112 on purpose.

A host or display entry can set `view_only`. While it is on, `ft-appless` keeps streaming but sends no pointer, button, scroll, key, or blur input to the Mac, so VR hand rays don't move its cursor:

```sh
layout/ft-layout remote host my-mac view_only=on            # every display of the host
layout/ft-layout remote set my-display view_only=off        # this display overrides the host
layout/ft-layout remote set my-display view_only=none       # inherit again
layout/ft-layout remote list                                # shows "view-only"
```

- `stream/route_settings.h`: `KeyboardSettingsOf` merges `kb_layout`, `keymap`, and `view_only` from the host entry, then the display entry.
- `stream/ft-appless.cpp`: `LoadInputSettings` applies them at start and reloads them within 2 seconds of a layout change; turning `view_only` on releases held keys and buttons first. `--view-only` forces it on from the command line.
- `layout/ft_layout.py` and `layout/ft_remotekeys.py`: `view_only=on|off|none` on `remote host` and `remote set`, and `view-only` in `remote list`.
- Offline tests: `stream/test/route-settings-test.cpp` (`scripts/test-route-settings.sh`) and `layout/tests/test_remote_apple.py`.

### Slow-hands alert and head-following notice

Proposed upstream as [PR #118](https://github.com/Frametop/frametop/pull/118).

`hands/ft-camwatch` watches XRService's log for the post-suspend upper-camera re-sync loop (`Sync done fully for cam`, threshold `CAMWATCH_SYNC_PER_MIN=100`), posts a desktop notification with a **Restart SteamVR** button (which restarts SteamVR and relaunches the desktop), and shows an 8-second head-following notice (`layout/countdown/build/ft-reset-timer --notice ...`, `CAMWATCH_BANNER_S=8`). It waits while Frametop is paused for a VR game. See [rendered-hands.md](../hands/rendered-hands.md#the-re-sync-loop) and [layout/countdown/README.md](../layout/countdown/README.md#notices).

Install or refresh the user unit after changing releases:

```sh
R=~/.local/share/frametop/releases/current
sed "s|@REPO@|$(readlink -f "$R")|g" "$R/hands/frametop-camwatch.service" > ~/.config/systemd/user/frametop-camwatch.service
systemctl --user daemon-reload && systemctl --user enable --now frametop-camwatch.service
$R/hands/ft-camwatch --notify-test
```

### Small reliability fixes

- **Cached tool root (`screens/vr.cpp`):** `ft-screens` resolves its repo root once in `ft_vr_init` instead of calling `realpath("/proc/self/exe")` on every `ft-layout` launch, so `scripts/fast-install --no-restart` does not break reset/scale commands. Proposed upstream as [PR #119](https://github.com/Frametop/frametop/pull/119).
- **Late remote displays go where the screens were arranged from (`layout/ft_layout.py`, `layout/ft_remoteaway.py`):** `arranged_anchor()` places a remote display that starts after the screens were arranged (`remote add`, `remote connect`, a PC back from `remote away`) from `ft_arrangedfrom.asked()`, the frame a save counts in, so it lands in its slot whichever way you look as it connects. With nothing arranged it falls back to `remote_anchor()`. Proposed upstream as [PR #120](https://github.com/Frametop/frametop/pull/120); until 30 November 2026 the fork worked the anchor out from Screen 1's pose instead.

### Build on a Mac: `fast-install prebuild` and `--prebuilt`

Proposed upstream as [PR #121](https://github.com/Frametop/frametop/pull/121).

An Apple Silicon Mac is arm64 like the Frame, so the release's own image runs natively in Docker or Podman there, with no emulation and no cross-compiler. `scripts/fast-install prebuild` builds the components a commit changes since the image's commit, inside that image. It mounts the stage at the Frame's own path (`/home/steamos/.cache/frametop-fast/src`), so the build paths inside the programs match the Frame's. It writes the programs and a `manifest.json` (the release commit, each component's fast-install inputs hash, and each file's SHA-256). On the Frame, `fast-install --prebuilt=DIR` installs those programs instead of building. It refuses unless the release commit matches, every component it needs was built from the same sources, and every file is unchanged.

```sh
# Mac, once per release: load the image from that release's Frametop.zip
gh release download v0.3.0-exp.33 -R Frametop/frametop -p Frametop.zip -p SHA256SUMS
shasum -a 256 -c --ignore-missing SHA256SUMS && unzip Frametop.zip Frametop/frametop-image.tar
docker load -i Frametop/frametop-image.tar            # localhost/frametop:0.3.0-exp.33

# Mac, per commit: build, and run the test gate in the same image
scripts/fast-install prebuild HEAD --image=localhost/frametop:0.3.0-exp.33   # -> build/prebuilt-<commit>
# (ft dev test, but with TMPDIR=/tmp: Docker Desktop's file sharing can't hold the Unix sockets
# testbench's tests would otherwise make under the mounted build/ folder)
docker run --rm -v "$PWD":/src/frametop -w /src/frametop --sysctl net.unix.max_dgram_qlen=512 \
  -e TMPDIR=/tmp localhost/frametop:0.3.0-exp.33 just test

# Frame: push the commit, copy the folder whole, then install that commit without building
rsync -a --delete build/prebuilt-<commit>/ frame:.cache/frametop-prebuilt/
ssh frame 'cd ~/dev/frametop && git fetch origin && git checkout -B personal origin/personal && scripts/fast-install --prebuilt=$HOME/.cache/frametop-prebuilt --no-restart'
```

The Mac keeps its stage and build caches in `~/.cache/frametop-prebuild/home` and its build logs beside that folder. A new release needs its own image, and the same commit needs prebuilding again against it.

## Verify changes

Run offline checks inside the release container (`just test`) or selectively:

```sh
./scripts/test-route-settings.sh
python3 -m unittest discover -s layout/tests -v
python3 -m unittest discover -s layout/countdown/tests -v
python3 -m unittest hands/tests/test_camwatch.py -v
git diff --check
```

## Keep the fork up to date

Preserve the previous `personal` tip as a backup branch before rebasing onto a newer upstream release. Retire local commits whenever upstream adopts equivalent behavior, rerun the container tests, install the new upstream release, apply `personal` with `scripts/fast-install`, and rewrite `frametop-camwatch.service` to the new release folder.
