# Opus 코드 리뷰 · tizen-core 서브 스레드 TIDL 전환 검증 보고서

- **작성일**: 2026-12-20
- **저장소**: `dali-action-provider` (branch `main`, 로컬 커밋만, 원격 푸시 없음)
- **기준 커밋**: `12e1d91` → 최종 `ea2c1e9` (커밋 7개, 아래 6절)
- **검증 타깃**: `tizen-ornn` (`127.0.0.1:44097`, `x86_64`, `1024x768`), tizen-core 0.4.6, rpc-port 1.21.28, capi-appfw-tizen-action 1.13.1
- **빌드 기준**: C++17 `-Wall -Wextra -Werror`, `gen/` 수동 편집 없음

---

## 1. 결과 요약

| 항목 | 결과 |
| :--- | :--- |
| 전체 25개 패키지 빌드 (DALi/Tizen 구성) | **rc=0, 경고 0건, 오류 0건** |
| 커밋별 단독 빌드 (7개 커밋) | **7/7 빌드 성공, 경고 0건** |
| GTest | **30개 스위트, 77/77 PASS** (신규 `action-common-worker-tests` 포함) |
| `scripts/tests` (`verify_dlog.py`) | **6/6 OK** |
| 반복 실행 (flaky 확인) | worker-tests ×100, service-common ×100, action-common ×30 전부 PASS |
| 서명 | **25/25** (`action-provider-test-platform`, ZIP 무결성 25/25) |
| `pkgcmd -i` (tizen-ornn) | **차단 해소 확인** — 25/25 설치 `end ok`, 설치 바이너리 md5 = 빌드 산출물 md5 |
| Aurum strict (`--skip-trace-sequence` 미사용) | **21/21 PASS** (클린 재설치 직후) |
| UI 프로세스 `tidl-worker` 스레드 | **21/21 앱에서 확인** (`/proc/<pid>/task/*/comm`) |
| Service 프로세스 `ipc-worker` 스레드 | BG 액션 3종 호출 후 3/3 서비스에서 확인 |
| 결정적 종료 (`app_launcher -t`) | `tidl_worker_stopped dropped=0` → `ui_terminated` 순서 확인 (3개 앱) |

---

## 2. 코드 리뷰 결과 및 수정 (RED → GREEN)

| # | 심각도 | 위치 | 문제 | 수정 | 회귀 테스트 (RED 근거) |
| :---: | :---: | :--- | :--- | :--- | :--- |
| 1 | Major | `AnnotatedViewRegistry` | 레지스트리 뮤텍스를 쥔 채 `DALI_TRACE` 싱크를 호출 → 싱크가 레지스트리를 재진입하면 교착 | 트레이스를 잠금 해제 후 발행 | `TraceSinkCanReenterRegistry` (RED: `SIGALRM` 교착) |
| 2 | Major | `AnnotatedViewRegistry` | `Clear()`+`Register()` 재구성 중 워커 스레드가 반쯤 빈 목록을 읽음 | `RebuildScope`로 스테이징 후 원자적 게시 | `RebuildPublishesWholeListAtomically` (RED: 부분 스냅샷 23,521회) |
| 3 | Major (보안) | `PluginBridgeServer` | `rpc_port_get_peer_info()` 실패 시 uid 검사를 건너뛰고 요청 허용 (fail-open) | `IsTrustedBridgePeer()`로 fail-closed, `peer_info_err=` 추적 | `RejectsCallersWithUnknownCredentials` (RED: `EXPECT_FALSE` 실패) |
| 4 | Minor | `StateStore` | raw SQL 도메인 트랜잭션 커밋이 `state_write_ok`를 남기지 않아 strict 시퀀스 검증 실패 (7개 앱) | 최상위 `RunInTransaction` 커밋마다 `state_write_ok target=tx` 1회, `SetValue`/`DeleteValue`는 키 이벤트 유지 | `DomainTransactionCommitEmitsOneWriteEvent` (RED: 이벤트 0건) |
| 5 | Minor | `ServiceAppBase` | 생성 실패 경로마다 정리 코드가 달라 브리지/스토어 누수 가능 | `ReleaseResources()` 단일 경로 | `CreateFailureStopsWorkerAndPluginBridge` (신규 API라 RED 미실행) |
| 6 | Perf | `StateWatcher` | 500 ms `poll()` 타임아웃으로 초당 2회 불필요 기상 | stop pipe 기반 무기한 대기 (이벤트 구동) | 기존 watcher 테스트 GREEN (DALi 경로 RED 미실행) |
| 7 | Agent | Presentation | 기록 목록이 `hint=select_item`을 광고하지만 행에 탭 동작이 없음 | 행마다 `Show again` (`ShowNudge` 재표시) | Aurum strict `presentation` PASS |

검토했으나 변경하지 않은 항목:
- 도메인 모델의 `sqlite3_prepare_v2` 직접 호출 181건은 파라미터 바인딩을 이미 사용하므로 유지했습니다.
- `EnsureSeeded()`는 메인 스레드 모델로 유지했습니다(최초 1회).

---

## 3. tizen-core 서브 스레드 TIDL 설계

```mermaid
flowchart LR
  subgraph UI["UI 프로세스 (OneUiAppBase)"]
    Main["메인 스레드 (DALi)\nStateStore #1 · View 갱신"]
    W["tidl-worker 스레드\n(tizen_core_task, use_thread=true)\nStateStore #2 · FG/View Stub"]
    W -- "PostToUi() → g_idle_add" --> Main
    Main -- "ViewRegistry().Rebuild() 원자 게시" --> W
  end
  subgraph SVC["Service 프로세스 (ServiceAppBase)"]
    IW["ipc-worker 스레드\nBG Stub · PluginBridgeServer"]
  end
  Router["Tizen Action Framework"] -->|rpc-port| W
  Router -->|rpc-port| IW
  W <-->|SQLite WAL| DB[("state.db")]
  Main <-->|SQLite WAL| DB
  IW <-->|SQLite WAL| DB
```

- **`TizenCoreWorker`** (`shared/action-common/.../tizen_core_worker.h`):
  - `tizen_core_task_create(name, true)`로 전용 스레드와 GMainContext를 만듭니다.
  - 작업은 자체 뮤텍스 FIFO 큐에 넣고, 큐가 빈 상태에서 채워질 때 idle job 하나만 예약합니다.
  - `InvokeSync()`는 워커 스레드에서 호출되면 인라인으로 실행해 교착을 막습니다.
  - 작업 예외는 `tidl_worker_err`로 격리합니다.
  - `Stop()` 순서: 새 작업 거부 → 배리어로 수락된 작업 모두 실행 → `task_quit`/`task_destroy`(스레드 join) → `tizen_core_shutdown`. 워커 스레드에서 호출된 `Stop()`은 거부합니다(`stop_on_worker_thread`).
- **`TidlWorkerHost`**: 워커 스레드에서 전용 `StateStore` 연결을 열고, `Install(installer)`로 Stub/모델을 워커에서 생성·`Listen`합니다.
  - rpc-port `Stub::Listen`과 생성된 `LocalExecution`은 생성 시점의 thread-default GMainContext를 캡처하므로, 반드시 워커 스레드에서 생성·해제해야 합니다.
  - `Stop()`은 바인딩을 역순으로 워커에서 해제한 뒤 스토어를 닫고 워커를 종료합니다.
- **UI 통합 (`OneUiAppBase`)**:
  - 앱은 `InstallTidlBindings([this](StateStore& worker_store) { ... })`로 `TidlBindingSet`을 반환합니다.
  - FG 콜백의 UI 갱신은 `PostToUi()`로 메인 루프에 위임하며, `alive_` 가드로 종료 후 실행을 막습니다.
  - `OnTerminate()`: `alive_=false` → `tidl_host_.Stop()` → watcher 정지 → 스토어 닫기 → `ui_terminated`.
- **Service 통합 (`ServiceAppBase`)**:
  - `ipc-worker` 호스트에서 BG Stub을 설치합니다.
  - `EnablePluginBridge(factory)`는 워커 스토어로 디스패처를 만든 뒤 브리지를 워커에서 시작합니다.
- **스레드 안전성**:
  - `StateStore`는 스레드별 연결(WAL)을 사용합니다.
  - `AnnotatedViewRegistry`는 뮤텍스와 원자 게시를 사용하고, 트레이스는 잠금 밖에서 발행합니다.
  - `DALI_TRACE` 싱크는 재진입이 안전합니다.

### 3.1 GTest (`action-common-worker-tests`, 10건)

| 테스트 | 검증 내용 |
| :--- | :--- |
| `RunsJobsOffTheCallingThread` | 다른 thread id + 기본 GMainContext가 아닌 thread-default context |
| `StopRunsQueuedJobsInFifoOrder` | `Stop()`이 수락된 작업을 FIFO로 모두 실행 |
| `RejectsJobsOutsideRunningWindow` | 시작 전/종료 후 작업 거부, 재시작 가능 |
| `NestedInvokeAndStopOnWorkerDoNotDeadlock` | 워커 내 `InvokeSync` 인라인, 워커 내 `Stop` 거부 |
| `ThrowingJobIsContained` | 예외 격리 후 다음 작업 정상 실행 |
| `ConcurrentPostersAreSerializedOnWorker` | 다중 게시자 작업이 단일 워커 스레드에서 직렬 실행 |
| `InstallsAndReleasesBindingsOnWorker` | 바인딩 생성·해제 스레드 = 워커, 해제 순서 역순 {3,2,1} |
| `RejectsFailedInstallers` | null 설치자/null 반환/예외 → `tidl_worker_err` |
| `StartFailsCleanlyWhenStoreCannotOpen` | 스토어 실패 시 워커 정지 |
| `WorkerAndMainConnectionsWriteConcurrently` | 워커/메인 각 150회 동시 쓰기, generation +300 |

호스트 실행 시 sysroot `libglib-2.0.so.0`이 rootstrap 스텁이므로 실제 `glib2`/`capi-system-resource` 런타임 라이브러리를 별도 디렉터리에 두고 `--library-path` 앞에 추가합니다([빌드 가이드 3.2절](../docs/build-and-packaging.md)).

---

## 4. UI 다듬기 및 Agent-readiness

- **미디어 진행 바 대비**:
  - Music/Video를 `OneUiMeterBar`와 `DarkMediaMeterPalette`로 교체했습니다(트랙 `#1E293B`, 필 indigo `#A5B4FC` / sky `#38BDF8`).
  - 기존 `#818CF8` on `#334155`는 WCAG 4.5:1 미만이었고, 신규 팔레트는 4.5:1 이상입니다(`MeterPaletteTest`).
- **경량 빠른 입력**:
  - Browser에 상시 옴니박스(`browser.omnibox.input`, role `searchbox`)를 추가했습니다. 유효한 URL은 열고 그 외는 검색합니다.
  - Calendar·Reminder(검색 + 빠른 추가)와 Settings(검색)는 기존 기능을 유지합니다.
- **ko_KR 런타임 전환**:
  - `OneUiStrings::SetLocaleFromEnvironment()`(LANGUAGE > LC_ALL > LC_MESSAGES > LANG)와 기존 `OnLanguageChanged` 경로가 있습니다.
  - 모든 내장 키의 ko_KR↔en_US 왕복을 GTest로 확인했습니다.
- **Common_View 주석 감사**:
  - 역할 16건을 표준 20종(button, switch, checkbox, slider, textbox, searchbox, list, listitem, grid, navigation, tab, tablist, dialog, image, chart, media, region, banner, status, toolbar)으로 정규화했습니다.
  - 빈 `extra`에는 역할별 기본 `action_hint`를 채웁니다.
  - 오류 사유는 "View not found: <id>. N view(s) are annotated ...; call View_GetAnnotatedViews" 형식으로 다음 행동을 안내합니다.

| Music/Video 미터 (Video) | Browser 옴니박스 | Presentation `Show again` |
| :---: | :---: | :---: |
| ![video](opus-tizen-core/video_meter_after.png) | ![browser](opus-tizen-core/browser_omnibox_after.png) | ![presentation](opus-tizen-core/presentation_replay_after.png) |

---

## 5. tizen-ornn 실기 검증

### 5.1 설치
- `/run/esd/rpc/EventSystem` 소켓이 복구된 상태에서 `sdb install`(`pkgcmd -i`)이 정상 동작했습니다(music 3.8초 `end ok`).
- `esd.service`와 `D1219-1110`은 건드리지 않았습니다.
- 25개 패키지 `pkgcmd -u` → `install`(클린 재설치) 모두 `end ok`였습니다.
- 앱 데이터 디렉터리가 초기화된 것을 확인했습니다.

### 5.2 Aurum strict (DALI_TRACE 시퀀스 + 화면 diff + state generation)
- 입력 백엔드: Aurum `click`은 `/dev/uinput` 부재로 거부되어 게스트 Virtio Tablet/Keyboard evdev로 폴백했습니다.
- 헬스체크·스크린샷은 Aurum을 사용했습니다.

| Wave | 앱 | 컨트롤 | 화면 diff | gen | DALI_TRACE 시퀀스 | 결과 |
| :---: | :--- | :--- | :---: | :---: | :--- | :---: |
| W2 | `settings` | Nav: Sound Output | 32.76% | 1→2 | ui_created → ui_nav_selected → state_write_ok | PASS |
| W2 | `calendar` | Button: Full Month Agenda | 17.06% | 1→1 | ui_created → ui_click | PASS |
| W2 | `reminder` | Nav: Today (2) | 23.09% | 1→1 | ui_created → ui_nav_selected | PASS |
| W2 | `photo` | Tab: Albums | 14.45% | 1→1 | ui_created → ui_click | PASS |
| W2 | `health` | Button: Start Morning Yoga | 19.99% | 1→3 | ui_created → ui_click → state_write_ok | PASS |
| W3 | `broadcast` | Tab: Favorites | 32.41% | 1→1 | ui_created → ui_click | PASS |
| W3 | `music` | Tab: Playlists | 8.78% | 1→1 | ui_created → ui_click | PASS |
| W3 | `video` | Tab: Series | 21.45% | 1→1 | ui_created → ui_click | PASS |
| W3 | `art` | Tab: Favorites | 16.41% | 1→1 | ui_created → ui_click | PASS |
| W3 | `camera` | Button: 2x Zoom | 0.29% | 1→2 | ui_created → ui_click → state_write_ok | PASS |
| W4 | `iot` | Scene: Good Morning | 0.90% | 1→2 | ui_created → ui_click → state_write_ok | PASS |
| W4 | `gaming` | Genre: fps | 0.11% | 1→2 | ui_created → ui_click → state_write_ok | PASS |
| W4 | `multiview` | Layout: Split 2 | 0.09% | 1→3 | ui_created → ui_click → state_write_ok | PASS |
| W4 | `browser` | Button: + Tab | 7.50% | 1→2 | ui_created → ui_click → state_write_ok | PASS |
| W4 | `screenshare` | Mode: Mirroring | 12.79% | 1→3 | ui_created → ui_click → state_write_ok | PASS |
| W5 | `system` | Master: Preset 50% | 0.40% | 1→2 | ui_created → ui_click → state_write_ok | PASS |
| W5 | `appaccount` | Profile: Switch (Kids) | 8.09% | 1→2 | ui_created → ui_click → state_write_ok | PASS |
| W5 | `profile` | Tab: Manage | 0.60% | 1→2 | ui_created → ui_click → state_write_ok | PASS |
| W5 | `home` | Tab: Live | 20.87% | 1→2 | ui_created → ui_tab_selected → state_write_ok | PASS |
| W5 | `presentation` | History: Show again | 28.61% | 3→5 | ui_created → ui_click → state_write_ok | PASS |
| W5 | `securitycenter` | Tab: EDP | 8.62% | 1→2 | ui_created → ui_click → state_write_ok | PASS |

- 최초 strict 실행은 8/21이었습니다. 원인은 두 가지였습니다.
  - (a) raw SQL 커밋에 `state_write_ok`가 없었습니다(2절 #4에서 수정).
  - (b) 이전 실행에서 누적된 앱 상태와 클릭 좌표 불일치 때문에 화면 변화가 없었습니다.
- (b)는 클린 재설치와 결정적 좌표(`browser`, `profile`, `presentation`)로 해소했습니다.
- 일부 컨트롤(예: Camera `2x`)은 절대값을 설정하므로, strict 실행은 **클린 설치 직후** 기준으로 해석해야 합니다.

### 5.3 RSS / 지연 (UI 21개, 클린 설치 후 콜드 스타트)
- `launch→ui_created`: 타깃 `date`부터 `ui_created` 로그 시각까지(타깃 시계 기준)입니다.
- RSS/PSS: 기동 1.5초 후 `/proc/<pid>/status`, `smaps_rollup` 값입니다.
- `View RTT`: 호스트에서 `sdb shell action-tool`로 `View_GetAnnotatedViews`를 5회 호출한 왕복 중앙값이며 sdb 오버헤드를 포함합니다.

| 앱 | launch→ui_created (ms) | RSS (MiB) | PSS (MiB) | 스레드 | View RTT 중앙값 (ms) |
| :--- | :---: | :---: | :---: | :---: | :---: |
| `settings` | 157 | 57.4 | 19.1 | 12 | 131 |
| `calendar` | 153 | 56.9 | 19.5 | 12 | 140 |
| `reminder` | 155 | 57.4 | 19.2 | 22 | 134 |
| `photo` | 157 | 56.2 | 18.1 | 12 | 152 |
| `health` | 156 | 56.5 | 18.6 | 12 | 140 |
| `broadcast` | 127 | 55.7 | 17.9 | 12 | 136 |
| `music` | 133 | 56.4 | 18.3 | 12 | 129 |
| `video` | 138 | 56.9 | 18.7 | 12 | 146 |
| `art` | 133 | 55.1 | 17.2 | 12 | 138 |
| `camera` | 149 | 55.1 | 17.4 | 12 | 140 |
| `iot` | 143 | 56.2 | 18.7 | 12 | 154 |
| `gaming` | 155 | 55.2 | 17.6 | 12 | 138 |
| `multiview` | 148 | 54.9 | 17.2 | 12 | 143 |
| `browser` | 166 | 55.7 | 18.2 | 12 | 151 |
| `screenshare` | 149 | 54.9 | 17.0 | 12 | 152 |
| `system` | 142 | 55.6 | 17.8 | 12 | 137 |
| `appaccount` | 148 | 55.4 | 17.9 | 12 | 140 |
| `profile` | 136 | 54.2 | 17.1 | 12 | 148 |
| `home` | 147 | 55.0 | 17.2 | 12 | 142 |
| `presentation` | 128 | 54.8 | 17.1 | 12 | 143 |
| `securitycenter` | 136 | 54.5 | 17.1 | 12 | 135 |

- 범위: 기동 127~166 ms(중앙값 148), PSS 17.0~19.5 MiB(중앙값 17.9), View RTT 129~154 ms.
- 스레드 수는 `tidl-worker` 1개를 포함한 12개입니다(Reminder는 벡터 애니메이션 스레드로 22개).
- Service BG 액션 콜드 호출(`AppAccount_Get`, `Camera_GetStatus`, `Health_GetSummary`)은 271~334 ms였고, 각 서비스에 `ipc-worker` 스레드 1개가 있었습니다.
- 이번 세션에서는 전환 이전(`12e1d91`) 빌드로 같은 측정을 하지 않았으므로, 전·후 비교 수치는 제시하지 않습니다.

### 5.4 정리
- 타깃 `/tmp`는 실행 전 목록을 기준으로 비교했습니다.
- 실행 중 생긴 종료된 프로세스의 `dotnet-diagnostic-*` 소켓 125개만 삭제했습니다.
- 살아 있는 시스템 프로세스(`dotnet-hydra-loader`) 소켓 1개는 유지했습니다.

---

## 6. 로컬 커밋

| 커밋 | 내용 |
| :--- | :--- |
| `9f19633` | fix(action-common): 레지스트리 잠금 밖 트레이스, 원자 재구성, 표준 역할/힌트, 트랜잭션 커밋 트레이스, 이벤트 구동 watcher |
| `bf3edee` | fix(service-common): 자격 증명 미확인 브리지 호출 거부 |
| `456520e` | feat(oneui-dali): WCAG 미터 바, 환경 변수 로캘 선택 |
| `329c7a5` | feat(action-common): tizen-core TIDL 워커 호스트 + `OneUiAppBase` 통합 |
| `a01d35c` | refactor(service): Service TIDL Stub을 IPC 워커로 이전 (18개 서비스) |
| `89f58ea` | feat(apps): UI TIDL Stub 워커 이전 및 UI/주석 다듬기 (21개 UI) |
| `ea2c1e9` | test(verify): 결정적 Aurum 클릭 좌표 |

---

## 7. 미검증 및 한계

- **ko_KR 화면 확인**: 런타임 전환은 GTest로만 확인했습니다. 화면으로 확인하려면 타깃 시스템 언어(vconf)를 바꿔야 하는데, 이번 작업의 타깃 권한(읽기·설치 확인)을 벗어나므로 수행하지 않았습니다.
- **DALi 전용 경로 RED**: `OneUiAppBase` 로캘 초기화, `StateWatcher` 타임아웃 제거, inotify 병합은 호스트 GTest로 RED를 재현할 수 없어 실기 GREEN(Aurum strict, 종료 트레이스)으로만 확인했습니다.
- **armv7l 빌드**: 이번 작업에서는 x86_64만 빌드했습니다.
- **커밋별 테스트**: 커밋별로는 빌드만 확인했습니다. GTest는 최종 트리에서 실행했습니다.
