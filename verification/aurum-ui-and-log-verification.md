# Aurum UI 자동화 및 구조화 `dlog` 검증 보고서

- **작성일**: 2026-12-20
- **저장소**: `dali-action-provider` (branch `main`, 기준 커밋 `7e29763` 이후 스택)
- **검증 타깃**: `tizen-ornn` headed VM (`127.0.0.1:44097`, `x86_64`, `1024x768`, `gl=on`, 커널 `6.12.80-tizen-qemu`)
- **빌드 기준**: 100% C++17, `-std=c++17 -Wall -Wextra -Werror` (**경고 0건, 오류 0건**)

---

## 1. 핵심 결과 요약

| 항목 | 목표 | 검증 결과 | 상태 |
| :--- | :--- | :--- | :---: |
| 구조화 `DALI_TRACE` 로거 (`shared/`) | `action-common`, `oneui-dali`, `service-common`, `plugin-common` 연동 | 구현 및 단위 테스트 포함 완료 (순환 의존성 없이 콜백 훅 분리) | **PASS** |
| 21개 UI 앱 이벤트 계측 | 버튼·탭·내비·스위치·체크박스·`Action` 콜백 | **21/21개 UI 앱 계측 완료** (`FocusManager` 포커스 이동 자동 계측 포함) | **PASS** |
| `scripts/verify_dlog.py` + 단위 테스트 | 이벤트 시퀀스, 크래시/예상 외 `E`/`F`, negative `action_err` | **6/6 단위 테스트 PASS** (`0.001s`) | **PASS** |
| GTest 전체 스위트 | 기존 52건 + 신규 `TraceLogTest`, `TraceHookTest` | **29/29 스위트, 54/54 PASS** (실패 0건) | **PASS** |
| 전체 25개 패키지 빌드·서명·ZIP 무결성 | 22 TPK + 3 Plugin RPK | **25/25 빌드(경고 0)·서명·ZIP 검증 완료** (`tmpdir/T1220-1/pkgs/`) | **PASS** |
| Aurum 세션·화면 캡처 및 실기 UI 조작 | 21개 UI 앱 클릭/탭 + `Tab` 포커스 + 상태/화면 확인 + 크래시/`E`/`F` 0건 | **21/21개 UI 앱 화면 전이·상태/뷰 확인·크래시/`E`/`F` 0건 PASS** (입력: Virtio evdev 폴백, 캡처: Aurum `takeScreenshot`) | **PASS (폴백 명시)** |
| 신규 TPK `tizen-ornn` 재설치 및 라이브 `DALI_TRACE` 시퀀스 | `pkgcmd -i` + `verify_dlog.py` 실기 시퀀스 | 동시 실행 중인 `D1219-1110`의 `eventsystem-0.1.67` 소켓 불일치로 `pkgcmd -i` 실패 (`RegisterPkgEvent error_code: -9`) | **BLOCKED (외부 환경)** |
| Aurum gRPC `click`/`tap`/`move`/`key` 직접 입력 | `org.tizen.aurum-bootstrap` v1.0.14 | 게스트 커널 `/dev/uinput` 부재로 E20 `ensureInputGenerator: -12` (`status=2`) | **BLOCKED (VM 커널)** |

---

## 2. 구조화 `dlog` 트레이스 계층 설계

- **태그**: `DALI_TRACE` (`shared/action-common/include/action_common/trace_log.h`)
- **포맷**:
  `evt=<event> app=<pkgid> target=<widget_or_action> status=<ok|err> detail=<kv_or_msg>`
- **라이브러리별 연동**:
  - `shared/oneui-dali` (`trace_hook.{h,cc}`): `action-common`/`dlog` 순환 의존성 없이 경량 콜백 훅 제공. `OneUiScaffold::BindWindowResize` → `ui_resized`, `OneUiListItem::BindToggleTrace` → `ui_switch_toggled`
  - `shared/action-common` (`trace_log.{h,cc}`, `oneui_app_base.cc`, `state_store.cc`, `annotated_view_registry.cc`): `ui_created`, `ui_terminated`, `ui_state_synced`, `ui_focus_changed`(`FocusManager` + 레지스트리), `state_reload_ok/err`, `state_write_ok/err`, `View_FindById` 미일치 시 `action_err`(`WARN` 레벨)
  - `shared/service-common` (`service_app_base.cc`, `plugin_bridge_server.cc`): `svc_created`, `state_reload_ok/err`, `plugin_ipc_ok/err`, `action_err`
  - `shared/plugin-common` (`plugin_abi.cc`, `plugin_bridge_client.cc`): `action_in`, `action_out`, `action_err`, `plugin_ipc_ok/err`
- **로그 레벨 정책**: 정상 이벤트는 `INFO`, 예상된 입력 거부(`action_err`)는 `WARN`, 실제 저장소/IPC 장애(`state_write_err`, `state_reload_err`, `plugin_ipc_err`)는 `ERROR`로 기록합니다.
- **검증기 (`scripts/verify_dlog.py`)**:
  - `dlogutil -v threadtime` 행을 정규식으로 엄격 파싱하며 `SDBD_TRACE_*` 셸 명령 에코 행은 제외합니다.
  - 순서 기반 부분 시퀀스 매칭(`a|b`, `evt:status`), 크래시(`SIGSEGV`/`SIGABRT`/`backtrace` 등), `DALI_*`/`ONEUI_*` 예상 외 `E`/`F` 로그, 금지 이벤트 차단을 검증합니다.
  - `--mode negative`에서 `action_err:err` 발행을 확인하면서 크래시 및 `state_write_err`/`plugin_ipc_err` 부재를 동시에 보장합니다.

---

## 3. `tizen-ornn` 환경 진단 및 차단 사유 (실측 근거)

### 3.1 Aurum 입력 RPC 차단 (`tizen-ornn` 커널 `/dev/uinput` 부재)
- `org.tizen.aurum-bootstrap` v1.0.14는 `http://tizen.org/privilege/inputgenerator` 및 `screenshot` 권한 검증을 정상 통과합니다.
- `getScreenSize`(`1024x768`)와 `takeScreenshot(getPixels=true)`(raw BGRA → PNG)는 정상 동작하며, `dumpObjectTree`는 네이티브 DALi/NUI 특성상 `status: 0, root_count: 0`을 반환합니다.
- 그러나 `click`/`tap`/`move`/`key`는 모두 `RspStatus::ERROR(2)`를 반환합니다. 게스트 `dlog` 확인 결과:
  - `W/E20: e_devicemgr_create_virtual_device:1621 E_INPUT|[...] Failed to open /dev/uinput: (-1)`
  - `E/AURUM: ensureInputGenerator(598) > Failed to create input generator : -12`
  - 커널 `6.12.80-tizen-qemu`에는 `/dev/uinput`, `/lib/modules/`, `CONFIG_INPUT_UINPUT`이 없습니다.
- **적용한 실기 검증 방식**: `scripts/verify_aurum_ui.py --input-backend auto`는 `/dev/uinput` 부재를 감지하여 **화면 캡처·세션·트리는 Aurum**, **포인터 클릭·키보드 `Tab` 포커스는 게스트 Linux evdev(`QEMU Virtio Tablet /dev/input/event1`, `Virtio Keyboard /dev/input/event0`)**로 수행하며, 결과 JSON에 `input_backend: "evdev"`를 명시합니다.

### 3.2 신규 TPK 재설치 차단 (`D1219-1110` 동시 작업의 `esd` 소켓 불일치)
- 2026-12-20 05:51:37~38(본 작업 시작 직전) 동시 실행 중인 `D1219-1110`(`agent-cli ornn-run exec --slot 1`)이 `eventsystem-0.1.67`, `esd-mod-group-0.1.67`, `rpc-port-core-0.19.3`, `bundle-0.19.3`을 설치했습니다.
- 이후 `pkgcmd -i` 실행 시 `libeventsystem.so.0.1.67` 클라이언트가 `/run/esd/rpc/EventSystem`에 접속하려다 실패합니다(부팅 시 생성된 기존 소켓은 `/run/aul/rpcport/.d::org.tizen.appfw.service.esd::EventSystem`).
  - `E/RPC_PORT_CORE: HandshakeSync(261): Failed to connect. path(/run/esd/rpc/EventSystem), error(-2)`
  - `E/PKGMGR_CLIENT: api_stub.cc: pkgmgr_client_usr_install(200) > Thrown from RegisterPkgEvent(208) error_code: -9`
- 동시 작업 간섭 방지를 위해 `esd.service` 및 `/run/esd`를 변경하지 않았으며, 패키지 매니저를 우회하는 직접 덮어쓰기도 수행하지 않았습니다.
- 따라서 본 보고서의 **21개 앱 실기 클릭/화면/상태 결과는 직전 설치본(HEAD `7e29763`) 기준**이며, 신규 `DALI_TRACE` 바이너리(25/25 패키징·서명 완료)는 `tizen-ornn`의 `EventSystem` 정상화 후 즉시 재설치·재검증할 수 있습니다.

---

## 4. 전 21개 UI 앱 실기 검증 결과 표 (`1024x768`, Aurum 캡처 + evdev 클릭/포커스)

> **증명 기준**: (a) 전/후 스크린샷 픽셀 변화율 `diff_pct > 0.01%`, (b) `StateStore` `generation` 증가 또는 상태 비영속 탭/필터 화면 전이, (c) `verify_dlog.py` 크래시 및 `DALI_*`/`ONEUI_*` 예상 외 `E`/`F` 0건 (`--skip-trace-sequence`, 재설치 전).

| Wave | 앱 | 조작 대상 (`x, y`) | 픽셀 변화율 | `StateStore` `gen` | `Common_View` | `dlog` 크래시/`E`/`F` | Negative 프로브 | 결과 |
| :---: | :--- | :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| W2 | `settings` | Nav: Sound Output (`135, 300`) | `32.569%` | `104 -> 105` | 6 | 0건 | `View_FindById` **PASS** | **PASS** |
| W2 | `calendar` | Button: Full Month Agenda (`168, 90`) | `13.441%` | `26 -> 26` (뷰 전환) | 3 | 0건 | — | **PASS** |
| W2 | `reminder` | Nav: Today (`135, 148`) | `23.102%` | `18 -> 18` (필터 전환) | 3 | 0건 | — | **PASS** |
| W2 | `photo` | Tab: Albums (`141, 89`) | `14.448%` | `48 -> 48` (탭 전환) | 3 | 0건 | — | **PASS** |
| W2 | `health` | Button: Start Morning Yoga (`936, 567`) | `20.001%` | `7 -> 9` | 3 | 0건 | — | **PASS** |
| W3 | `broadcast` | Tab: Favorites (`185, 89`) | `22.470%` | `31 -> 31` (탭 전환) | 2 | 0건 | `View_FindById` **PASS** | **PASS** |
| W3 | `music` | Tab: Playlists (`133, 91`) | `8.777%` | `35 -> 35` (탭 전환) | 2 | 0건 | — | **PASS** |
| W3 | `video` | Tab: Series (`137, 91`) | `26.272%` | `32 -> 32` (탭 전환) | 2 | 0건 | — | **PASS** |
| W3 | `art` | Tab: Favorites (`144, 89`) | `25.172%` | `11 -> 11` (탭 전환) | 2 | 0건 | — | **PASS** |
| W3 | `camera` | Button: 2x Zoom (`404, 333`) | `0.295%` | `5 -> 6` | 3 | 0건 | — | **PASS** |
| W4 | `iot` | Scene: Good Morning (`278, 108`) | `1.095%` | `16 -> 17` | 3 | 0건 | `View_FindById` **PASS** | **PASS** |
| W4 | `gaming` | Genre: fps (`127, 200`) | `0.786%` | `17 -> 18` | 3 | 0건 | — | **PASS** |
| W4 | `multiview` | Layout: Split 2 (`63, 98`) | `22.604%` | `25 -> 27` | 3 | 0건 | — | **PASS** |
| W4 | `browser` | Button: + Tab (`643, 113`) | `7.204%` | `15 -> 16` | 3 | 0건 | — | **PASS** |
| W4 | `screenshare` | Mode: Mirroring (`766, 150`) | `12.791%` | `1 -> 3` | 3 | 0건 | — | **PASS** |
| W5 | `system` | Master: Preset 50% (`266, 217`) | `0.341%` | `37 -> 38` | 5 | 0건 | `View_FindById` **PASS** | **PASS** |
| W5 | `appaccount` | Profile: Switch Kids (`77, 505`) | `8.359%` | `9 -> 10` | 3 | 0건 | — | **PASS** |
| W5 | `profile` | Tab: Profiles (`68, 90`) | `0.557%` | `7 -> 8` | 2 | 0건 | — | **PASS** |
| W5 | `home` | Tab: Live (`137, 90`) | `20.885%` | `6 -> 7` | 2 | 0건 | — | **PASS** |
| W5 | `presentation` | `ShowNudge` 갱신 + 카드 포커스 (`200, 180`) | `24.517%` | `6 -> 8` | 2 | 0건 | — | **PASS** |
| W5 | `securitycenter` | Tab: EDP (`308, 91`) | `13.977%` | `8 -> 9` | 2 | 0건 | — | **PASS** |

- **집계**: **21/21 앱 PASS** (Wave별 Negative `View_FindById` 프로브 **4/4 PASS** — RPC 거부 반환 및 크래시/`E`/`F` 0건).
- **`presentation` 참고**: `Tizen.Entity.NudgeContent` 스키마의 `Type` enum이 `Text`/`Image`만 허용하므로 `action` 칩 대신 정식 `Presentation_ShowNudge` 호출(`arguments.nudge` 래퍼)로 화면 카드 갱신(`24.517%`, `gen=6->8`)과 카드 포커스 이동을 확인했습니다.
- **타깃 정리**: `/tmp/*.png`, `/tmp/dlog*.txt` 삭제 및 `tcp:50051` SDB 포워드 제거 완료.

---

## 5. 대표 전/후 스크린샷 (`verification/aurum/`)

| 앱 | 조작 전 (Before) | 조작 후 (After) |
| :--- | :---: | :---: |
| `settings` (`Nav: Sound Output`, `32.569%`) | ![settings before](aurum/settings_before.png) | ![settings after](aurum/settings_after.png) |
| `health` (`Start Morning Yoga`, `20.001%`) | ![health before](aurum/health_before.png) | ![health after](aurum/health_after.png) |
| `home` (`Tab: Live`, `20.885%`) | ![home before](aurum/home_before.png) | ![home after](aurum/home_after.png) |
| `securitycenter` (`Tab: EDP`, `13.977%`) | ![securitycenter before](aurum/securitycenter_before.png) | ![securitycenter after](aurum/securitycenter_after.png) |
| `presentation` (`ShowNudge`, `24.517%`) | ![presentation before](aurum/presentation_before.png) | ![presentation after](aurum/presentation_after.png) |

---

## 6. 차단 해소 후 즉시 재검증 절차

1. `tizen-ornn`의 `EventSystem` 소켓 경로 불일치 해소(동시 작업 `D1219-1110` 종료/복구) 후 서명된 신규 25개 패키지를 재설치합니다.
2. `--skip-trace-sequence` 옵션을 제거하고 엄격 모드로 실행해 21/21 앱의 `DALI_TRACE` 시퀀스 및 negative `action_err:err`를 확정합니다:
   ```bash
   python3 scripts/verify_aurum_ui.py \
     --serial 127.0.0.1:44097 \
     --input-backend auto \
     --apps all \
     --out-dir /path/to/aurum-captures \
     --logs-dir /path/to/aurum-logs \
     --report-json /path/to/aurum-report-strict.json
   ```
3. 향후 `CONFIG_INPUT_UINPUT`이 활성화된 커널/에뮬레이터에서는 `--input-backend aurum`으로 Aurum gRPC `click`/`key` 직접 경로까지 동일 스크립트로 검증할 수 있습니다.
