# Wave 0 Verification Report — DALi One UI Action Provider Suite

- **Task**: `T1219-6`
- **Date**: 2026-12-19
- **Target Repo**: `/home/hjhun/samba/workspace/appfw/dali-action-provider`
- **Test Target**: `tizen-ornn` headed VM (`127.0.0.1:44097`, `x86_64`, `1024x768`, `gl=on`, Tizen 11)
- **Reference Commits (unmodified)**:
  - `tizen-action`: `00a7f3840e4b83a1e9cd0a09b53360f9a6b8f63a` (1.13.1 + `#366301`)
  - `dali-application`: `cba247196f6ec7aa99aaaa11b596928f45bcd54b` (v1.2.5)
  - `dali-ui`: `b84b8643a7e0211a7b6e6e97201b5e9388154d50` (v3.0.4.11896)

## 1. Overlay Rootstrap & GBS Builds (`x86_64`)

| Component | Source / Slot | Result |
| :--- | :--- | :--- |
| `dali-application` 1.2.5 | GBS slot 4 (`gbs-rs`, no `--ccache`) | PASS (`error_count=0`, `check_passed=true`) |
| `dali-ui` 3.0.4.11896 | GBS slot 5 (`gbs-rs`, no `--ccache`) | PASS (`error_count=0`, 2 warnings) |
| `tizen-action` 1.13.1 (`00a7f38`) | GBS slot 1 (`gbs-rs`, no `--ccache`) | Built + installed to `BUILDROOT`; `%check` 1307/1309 PASS (1 SKIP, 1 FAIL: `DefaultEntityKindsTest.CatalogKeepsEntityKindRules` expected `20u`, got `87` due to catalog 1.13.2 backup) |
| Overlay sysroot | `tizen-10.0-emulator64.core` + GBS-built + `GBS-RPM/profiles/tizen/*` + `capi-appfw-tizen-action` 1.13.1 from slot 1 `BUILDROOT` | Assembled at `.work/sysroot-x86_64` |
| `dali-action-provider` compile | `-std=c++17 -Wall -Wextra -Werror` (GCC 13.3.0) | **31/31 targets PASS, 0 warnings, 0 errors** |

> Note: `gbs-rs --ccache` failed with `ccache: command not found` inside the chroot; omitting `--ccache` resolved it cleanly.
> Note: Host `~/.local/bin/tidlc` is 3.2.1 (emits ambiguous `Write(int, long long&)` in `ImplSettings.cc`). Used `workspace/tidl/build/tools/action-toolchain/actionc/actionc` + `tidlc 3.4.8` via `scripts/gen_actions.py` with transitive entity closure (avoiding `MemoryFeed.entity`/`ContentPane.entity` `&` errors in `action2tidl`).

## 2. Unit Tests (GTest via overlay sysroot `ld-linux-x86-64.so.2`)

| Suite | Result |
| :--- | :--- |
| `oneui-dali-tests` (`OneUiTokensTest`, `OneUiStringsTest`, `ResponsiveMetricsTest`, `ResponsiveTrackerTest`) | 4/4 PASS (0 ms) |
| `action-common-tests` (`AnnotatedViewRegistryTest`, `StateStoreTest`, `StateWatcherTest`) | 3/3 PASS (87 ms) |
| `service-common-tests` (`ServiceAppBaseTest`) | 2/2 PASS (30 ms) |
| `plugin-common-tests` (`PluginAbiTest`) | 2/2 PASS (1 ms) |
| `settings-domain-tests` (`SettingsDomainStoreTest`) | 1/1 PASS (10 ms) |
| **Total** | **12/12 PASS (0 failures)** |

## 3. Catalog & Pilot Dual-TPK Installation (`tizen-ornn` `127.0.0.1:44097`)

- Built platform-signed catalog RPK `org.tizen.action-framework.default-actions.w0` (`res-version="2.0.0"`, `version="1.13.2"`, 374 files from slot 1 `BUILDROOT` of `00a7f38`).
  - Installed cleanly via `pkgcmd -i -t rpk` (`end ok`, 994 ms).
  - `dlog` confirmed: `Catalog resource selected: pkgid=org.tizen.action-framework.default-actions.w0, res-version=2.0.0`.
  - Note: `default-actions/plugin-actions/` in `00a7f38` is intentionally NOT globbed by `default-actions/CMakeLists.txt`. Provider-bundled plugin/appControl actions are registered by `org.tizen.dali.settings.tpk`.
- Packaged & signed Dual-TPK `org.tizen.dali.settings.tpk` (`1,252,168` bytes) with `native-signing` (`action-provider-test-platform`, excluding `.manifest.tmp`).
  - Note: `Tv_Tizen.Action.Settings_*` requires `platform` privilege level (initial `partner` install failed cleanly at `InsertProviders(1517)`).
  - Note: `http://tizen.org/metadata/action` entries must be declared inside `<ui-application>` (not `<manifest>`) for `pkgmgr` to deliver them to `PKGMGR_MDPARSER_PLUGIN_INSTALL` for a TPK.
  - Installed cleanly via `pkgcmd -i -t tpk` (`end ok`, 612 ms).
- `action-tool list-actions` counts: **116** (stock) → **124** (`00a7f38` catalog RPK) → **132** (+Settings TIDL) → **146** (+13 `plugin` + 1 `appControl`).
- Dual-TPK FG/BG `find-appids` routing verified:
  - `Common_Tizen.Action.View_FindById` → `org.tizen.dali.settings`
  - `Tv_Tizen.Action.Settings_OpenBluetoothSpeakerList` → `org.tizen.dali.settings`
  - `Tv_Tizen.Action.Settings_GetPairedBluetoothDevices` → `org.tizen.dali.settings.service`
  - `Tv_Tizen.Action.Settings_ConnectBluetoothDevice` → `org.tizen.dali.settings.service`

## 4. Live E2E Verification (`tizen-ornn` headed `1024x768`)

| Check | Action / Observation | Latency / Metric | Result |
| :--- | :--- | ---: | :--- |
| BG TIDL (UI stopped) | `Settings_GetPairedBluetoothDevices` (3 devices) | 177.7 ms | PASS (UI did not launch) |
| BG TIDL (UI stopped) | `Settings_ConnectBluetoothDevice` (`AA:BB:CC:DD:EE:01`, `replace`) | 20.8 ms (first reply 16.0 ms) | PASS (event `seq:1` + `seq:2` closed) |
| BG Negative | `Settings_ConnectBluetoothDevice` (`FF:FF:FF:FF:FF:FF`) | 10.4 ms | PASS (`isError:true`) |
| UI Launch (`1024x768`) | `window.Maximize(true)` + `window.Show()` → `Expanded 1024x768` | RSS `54.5 MB` (UI), `28.6 MB` (Svc) | PASS |
| `Common_View` (3 + neg) | `GetAnnotatedViews` / `FindById` / `GetFocusedView` / missing ID | 13.3 / 10.6 / 9.6 / 6.4 ms | PASS |
| FG TIDL (2) | `OpenBluetoothSpeakerList` / `OpenBluetoothDeviceList` | 37.3 / 9.8 ms | PASS (`EXECUTE_RATE_LIMITED` if back-to-back <1s) |
| `AppControl` (1) | `Settings_SetMagnificationZoom` (`percentage: "150"`) | 7.3–10.1 ms | PASS (`CurrentZoomLevel: "150"`) |
| Live State Sync | BG `ConnectBluetoothDevice` + `AppControl` zoom → UI `inotify` refresh | Visual + `FindById` verified | PASS |
| Plugin `.so` (4 libs, 13 actions) | `tizen-action-plugin-launcher` loaded `.so`s & returned JSON | 9.8–68.1 ms | **BLOCKED BY SANDBOX (Decision Needed)** |
| `dlogutil` stability | `DALI_SETTINGS_*` / `ONEUI_*` `E`/`F` logs | 0 crashes, 0 `E`/`F` | PASS (`/tmp/dlog.txt` & `/tmp/*.png` cleaned) |

Screenshots archived:
- `verification/wave0/settings_ui_1024x768.png` (initial One UI render)
- `verification/wave0/settings_ui_synced_1024x768.png` (live BG `ConnectBluetoothDevice` → blue Switch ON + `Output: Samsung Soundbar Q990` + `Zoom: 150%`)

## 5. Open Architectural Finding & Wave 1 Polish

1. **Bundled Plugin `.so` ↔ `StateStore` SMACK/DAC isolation (`decision_needed`):**
   - `/usr/lib/systemd/system/tizen-action-plugin-launcher.service` runs as `User=app_fw, Group=app_fw, SmackProcessLabel=System`.
   - `/opt/usr/home/owner/apps_rw/org.tizen.dali.settings/data/state.db` is `owner:system_share 0750` with label `User::Pkg::org.tizen.dali.settings`.
   - Confirmed via `su -s /bin/sh app_fw` (`Permission denied`) and live `action-tool` calls (`Failed to open shared Settings StateStore`).
   - **Recommended Option A (no SMACK bypass):** Expose a narrow `rpc-port` or `data-control` SQLite interface from `<service-application>` (`org.tizen.dali.<app>.service`) and have `shared/plugin-common` act as an IPC client for all 17 Dual-TPKs. (Wait for orchestrator/user approval before Wave 1.)
2. **Minor UI polish (Wave 1):** In `OneUiScaffold`, an empty `nav_container_` with `SetVisible(false)` still reserves `side_nav_width_dp` (240dp) in `StackLayout` `Expanded` mode; collapse width to 0 / omit from `body_row_` when empty.
3. **Minor packaging helper update:** Add `Tv_Tizen.Action.Settings_*` privilege-level mapping (`platform`) to `scripts/package_tpk.py` when generating Wave 1 catalog plan.
