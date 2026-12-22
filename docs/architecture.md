# 아키텍처 설계 (`dali-action-provider`)

`dali-action-provider`는 `tizen-action`(`#366301`, `00a7f38`) 최신 카탈로그를 기반으로 **전 컴포넌트 100% C++17(`-Wall -Wextra -Werror`)**로 구현된 Samsung One UI DALi 액션 프로바이더 스위트입니다.

---

## 1. 전체 계층 구조

```mermaid
flowchart TB
  Tool["action-tool / Agent"] --> Router["Tizen Action Framework"]
  Router -->|FG TIDL · Common_View 3종 · appControl| UI["UI 앱 (<ui-application>)<br/>OneUiAppBase : DaliApplication"]
  Router -->|BG TIDL (allowedBackground: true)| SVC["Service 앱 (<service-application>)<br/>ServiceAppBase (service_app_main)"]
  Router -->|Plugin Action| Launcher["tizen-action-plugin-launcher<br/>(SmackProcessLabel=System)"]
  Launcher --> SO["Plugin (.so)<br/>TIZEN_ACTION_EXECUTE"]
  SO -->|rpc-port: dali.plugin.bridge| SVC
  UI <-->|SQLite WAL + inotify| DB[("공유 state.db<br/>(app_get_data_path())")]
  SVC <-->|SQLite WAL| DB
  UI --> OneUI["shared/oneui-dali<br/>토큰 · 반응형 Breakpoint · 공통 컴포넌트"]
```

- **모듈 경계**:
  - `shared/oneui-dali`: Samsung One UI 6/7 디자인 토큰, 반응형 브레이크포인트, 공통 컴포넌트(`OneUiScaffold`, `OneUiCard`, `OneUiListItem`, `OneUiSearchBar`, `OneUiEmptyState`)
  - `shared/action-common`은 라이브러리 3개로 나뉩니다.
    - `action-core`: SQLite WAL `StateStore`, `inotify` 변경 감지기(`StateWatcher`), `AnnotatedViewRegistry`, trace, tizen-core 워커. DALi와 앱 프레임워크에 의존하지 않습니다.
    - `action-view`: 레지스트리를 `Common_View` 3종으로 노출하는 `AnnotatedViewProvider`
    - `action-ui`: `OneUiAppBase`(`DaliApplication` 상속), 포커스 저장·복원
  - `shared/view-gen`: 모든 UI 앱에 동일한 `actionc` 생성 코드 `ImplView.{h,cc}`를 한 번만 컴파일합니다.
  - `shared/service-common`: `ServiceAppBase`(`service_app_main` C++ 래퍼, 유휴 자동 종료), Option A `rpc-port` 플러그인 브리지 서버(`PluginBridgeServer`)
  - `shared/plugin-common`: 플러그인 `.so` C ABI 래퍼(`ExecutePluginAction`), Option A `rpc-port` 플러그인 브리지 클라이언트(`ForwardPluginAction`)
- **정적/동적 링크 정책**:
  - TPK 자립성을 보장하기 위해 `shared/`의 라이브러리는 모두 **정적 라이브러리(`.a`)**로 링크합니다.
  - UI 앱은 `action-ui`, Service·플러그인·도메인 모델은 `action-core`만 링크합니다. 플러그인 `.so`는 launcher 프로세스에 로드되므로 DALi·app-core에 의존하면 안 되며 `scripts/verify_artifacts.py`가 이를 검사합니다.
  - `plugin-actions` 모듈만 동적 공유 라이브러리(`.so`)로 TPK 또는 전용 RPK의 `lib/`에 패키징합니다.

---

## 2. Samsung One UI 디자인 시스템 & 반응형 레이아웃

### 2.1 디자인 토큰 (`OneUiTokens`)
- **테마**: Light / Dark 모드 지원(앱 도메인 특성에 따라 미디어·홈·게이밍·프레젠테이션·멀티뷰·스마트뷰는 Dark One UI, 설정·생산성·시스템·보안·계정은 Light One UI 중심 적용).
- **형태·간격**: 8dp 그리드 기반, 카드 `24dp` 라운드 코너, 버튼/필 `20dp` 라운드 코너, 다이얼로그/오버레이 `28dp` 라운드 코너.
- **타이포그래피**: Display / Title / Headline / Body / Caption 스케일 계층화.
- **고대비 미터 바**: 다크/라이트 배경 모두에서 선명하게 시인되도록 `ProgressBar` 대신 중첩 `StackLayout` 트랙·필 기반 고대비 바 미터(예: `System`, `ScreenShare`, `Browser`)를 사용합니다.
  - `OneUiMeterBar` + `DarkMediaMeterPalette`(Music/Video)는 WCAG `ContrastRatio()` 기준 4.5:1 이상을 단위 테스트로 보장합니다.
- **로캘**: `OneUiStrings::SetLocaleFromEnvironment()`가 `LANGUAGE > LC_ALL > LC_MESSAGES > LANG` 순으로 초기 로캘을 고르고, 실행 중 변경은 `OnLanguageChanged`로 반영합니다.

### 2.2 반응형 Breakpoint (`ResponsiveMetrics`)
`Window::ResizeSignal`과 연동하여 창 크기 변경 시 실시간으로 레이아웃 방향과 열 수를 전환합니다.

| Breakpoint | 기준 폭 | 대표 환경 | 레이아웃 전략 |
| :--- | :---: | :--- | :--- |
| `Compact` | `w < 600dp` | 모바일 세로 | 상단 헤더 + 단일 컬럼 수직 스크롤 |
| `Medium` | `600dp <= w < 1024dp` | 태블릿 · 기본 검증 환경(`1024x768`) | 2컬럼 Master-Detail 또는 2×2 카드 그리드 |
| `Expanded` | `w >= 1024dp` | FHD · TV · 와이드 | 확장 내비게이션 + 다중 컬럼 대시보드 |

---

## 3. Dual-TPK FG/BG 분리 및 `Common_View` 자동화

- **UI 앱 (`<ui-application>`)**:
  - `allowedBackground: false` 액션과 `appControl` 액션을 전담합니다.
  - 모든 UI 앱(21개)은 `Common_Tizen.Action.View_{FindById,GetAnnotatedViews,GetFocusedView}` 3종을 `AnnotatedViewRegistry`로 자동 노출합니다.
  - 역할은 표준 20종(ARIA 계열: `button`, `searchbox`, `list`, `grid`, `navigation`, `media`, `region`, `banner`, `toolbar` 등)으로 통일하고, `extra`가 비면 역할별 기본 `action_hint`를 채웁니다.
  - 화면 재구성은 `ViewRegistry().Rebuild()` 범위 안에서 수행되어 워커 스레드 독자는 항상 완전한 목록만 봅니다.
  - 오류 사유는 다음 행동(`View_GetAnnotatedViews` 호출)을 안내합니다.
- **Service 앱 (`<service-application>`, `<pkgid>.service`)**:
  - `allowedBackground: true` 액션(총 107개)을 창 기동 없이 백그라운드에서 전담 처리합니다.
  - `org.tizen.context`는 UI 앱이 없는 **순수 Service TPK**로 4개 BG TIDL 액션과 4개 플러그인 액션을 전담합니다.
- **메타데이터 분리**:
  - 각 TPK의 `tizen-manifest.xml.in`에서 `<ui-application>`과 `<service-application>`의 `http://tizen.org/metadata/action/provider` 선언을 엄격히 분리해 `action-tool` 라우팅 시 UI 불필요 기동을 방지합니다.

---

## 4. SQLite WAL + `inotify` 실시간 상태 동기화

- 동일 TPK 내 `<ui-application>`과 `<service-application>`은 패키지 공유 데이터 디렉터리(`app_get_data_path()`의 `state.db`)를 단일 진실 공급원(SSOT)으로 공유합니다.
- **동시성 및 무결성**:
  - SQLite `WAL` 모드, `synchronous=NORMAL`, `busy_timeout=5000`을 활성화합니다.
  - 모든 상태 변경은 `BEGIN IMMEDIATE ... COMMIT` 트랜잭션(`StateStore::RunInTransaction`)으로 수행되며 실패 시 자동 롤백됩니다.
  - 최상위 트랜잭션 커밋마다 `DALI_TRACE` `state_write_ok target=tx`를 1회 남겨 raw SQL 도메인 쓰기도 로그 시퀀스로 확인할 수 있습니다.
  - 스레드마다 별도 연결을 사용합니다(UI 메인, `tidl-worker`, Service `ipc-worker`·`bridge-worker`).
  - 모든 도메인 모델은 SQL 인젝션 방지를 위해 `sqlite3_prepare_v2` 파라미터 바인딩을 사용합니다.
- **실시간 UI 갱신**:
  - `StateWatcher`가 Linux `inotify`로 `state.db` 디렉터리를 감시합니다. 주기 타임아웃 없이 inotify와 stop pipe만 기다립니다(이벤트 구동).
  - WAL 파일 쓰기 이벤트는 커밋이 다른 연결에 보이기 전에 도착할 수 있습니다. 그래서 `StateStore`는 커밋이 끝난 뒤 `state.db`의 시각을 갱신해(`IN_ATTRIB`) 한 번 더 알립니다.
  - 외부 프로세스(Service 또는 Plugin 브리지 경유 변경)의 커밋이 감지되면 `g_idle_add`를 통해 DALi 메인 스레드로 안전하게 위임하여 UI를 갱신합니다.
  - UI 자신의 커밋은 외부 변경으로 세지 않습니다. 화면에서 상태를 쓴 코드는 직접 `ScheduleRefresh()`를 호출합니다.
- **화면 재구성 (`OneUiAppBase::ScheduleRefresh()`)**:
  - 메인 루프가 처리하기 전까지 들어온 요청은 한 번의 `RefreshContent()`로 합쳐집니다. 어느 스레드에서나 호출할 수 있고 종료 후에는 아무 일도 하지 않습니다.
  - `RefreshContent()`는 자식 view를 다시 만들어 포커스가 사라질 수 있습니다. 그래서 직전 포커스 위치(가장 가까운 `annotated_id`와 그 아래 이름·순서)를 기억했다가 `FocusManager`로 복원합니다. 그 view가 없어졌으면 가까운 상위 view를 선택합니다.

---

## 5. SMACK 안전 `rpc-port` Plugin IPC 브리지 (Option A)

### 배경
`tizen-action-plugin-launcher.service`는 `User=app_fw`, `SmackProcessLabel=System` 컨텍스트로 실행되기 때문에 `User::Pkg::<pkgid>` 샌드박스 내부의 `state.db` 파일을 직접 열 수 없습니다.

### 해결 구조
SMACK 정책이나 샌드박스를 우회하지 않고, 패키지 소유 `<service-application>`이 **`rpc-port` 서버(`PluginBridgeServer`, 포트 `dali.plugin.bridge`)**를 노출합니다.

1. 플러그인 `.so`(`TIZEN_ACTION_EXECUTE`)는 얇은 클라이언트로 `plugin_common::ForwardPluginAction()`만 호출합니다.
2. 요청 JSON이 `rpc-port`를 통해 `<pkgid>.service`의 `Handle*PluginAction()`으로 전달됩니다.
3. Service 앱이 자신의 권한 경계 안에서 SQLite WAL `StateStore`를 안전하게 읽기/쓰기하고 스키마 준수 JSON 응답을 반환합니다.
4. UI 앱은 `inotify`로 변경을 감지하여 화면에 즉시 반영합니다.

### 호출자 검증 (`BridgePeerVerifier`)
- uid가 `root` 또는 `app_fw`(301)이고, 커널이 연결 시점에 소켓에 기록한 SMACK 라벨(`SO_PEERSEC`)이 `System`인 호출자만 허용합니다.
- 한 사용자 세션의 모든 앱은 uid가 같으므로 자기 uid와 같다는 이유로는 허용하지 않습니다.
- 자격 증명이나 라벨을 읽지 못하면 거부합니다(fail-closed).

### 요청 크기 제한 (`plugin_bridge_limits.h`)
- 액션 이름·인자 JSON·호출자 JSON의 합계는 256 KiB까지입니다. 클라이언트가 Service에 연결하기 전에 검사합니다.
- 서버는 parcel에서 문자열을 꺼내기 전에 읽지 않은 크기(문자열당 5바이트 프레이밍 포함)를, 꺼낸 뒤에 합계를 다시 검사합니다.
- rpc-port는 서버 콜백이 크기를 알기 전에 parcel 전체를 수신하므로, 클라이언트 검사를 거치지 않은 요청의 수신 버퍼 할당은 막을 수 없습니다.

### 독립 RPK 플러그인 (3종)
UI/Service 앱이 없는 `plugin-actions` 3개 카테고리(`App`, `Control`, `Screen`)는 1:1 카테고리 RPK로 패키징됩니다.
- `org.tizen.plugin.app` (`11`개): 앱 조회/스토어/실행/종료 — **시스템 데몬 및 서비스 보호 가드** 내장(`org.tizen.homescreen` 등 종료 거부)
- `org.tizen.plugin.control` (`2`개): `PowerOn`/`PowerOff` — **안전 시뮬레이션 상태만 변경**(실제 VM/기기 전원 종료·재부팅 금지)
- `org.tizen.plugin.screen` (`1`개): `Analyze` — 구조화된 화면 분석 결과(`content_type`, `description`, `error`) 반환

---

## 6. tizen-core 서브 스레드 TIDL Stub

- **배경**: rpc-port `Stub::Listen`과 생성된 `LocalExecution`은 생성 시점의 thread-default GMainContext를 캡처합니다. 메인 스레드에서 Stub을 만들면 모든 TIDL 요청이 DALi 렌더링 루프와 경쟁합니다.
- **`TizenCoreWorker`**: `tizen_core_task_create(name, true)` 전용 스레드, FIFO 작업 큐, `Post`/`InvokeSync`, 예외 격리, 결정적 `Stop()`(수락된 작업 배리어 → `task_quit`/`task_destroy` join → `tizen_core_shutdown`).
  - 작업마다 idle job을 등록하지 않고, 워커 수명 동안 유지되는 GLib 소스 하나를 깨웁니다. 깨우기는 실패하지 않으므로 수락된 작업은 정확히 한 번 실행됩니다(자기 스레드에서 워커를 파괴하는 경우는 예외).
  - `Stop(last_job)`의 `last_job`은 다른 모든 작업 뒤에 워커 스레드에서 실행됩니다.
- **`TidlWorkerHost`**: 워커 스레드에서 전용 `StateStore`를 열고 `Install(installer)`로 Stub·모델을 워커에서 생성합니다. `Stop()`은 바인딩 해제(역순)와 스토어 닫기를 `last_job`으로 워커에서 실행합니다.
- **UI (`OneUiAppBase`)**:
  - `InstallTidlBindings()`로 `TidlBindingSet`(`Keep()`, 역순 해제)을 반환합니다.
  - FG 콜백의 화면 갱신은 `PostToUi()`(`g_idle_add` + `alive_` 가드)로 위임합니다.
  - `OnTerminate()`에서 워커를 먼저 정지합니다.
- **Service (`ServiceAppBase`)**:
  - `ipc-worker`에서 BG Stub을 설치합니다.
  - `EnablePluginBridge(factory)`는 별도 `bridge-worker`에서 자체 스토어 연결로 브리지를 시작합니다. 느린 브리지 호출자가 TIDL 액션을 지연시키지 않습니다.
  - 생성 실패는 `ReleaseResources()` 단일 경로로 정리합니다.
  - **유휴 자동 종료**: 두 워커가 60초 동안 요청을 처리하지 않으면 `service_app_exit()`를 호출합니다.
    - 연결 해제도 활동으로 셉니다. 액션 프레임워크가 `autoDispose: false` 액션의 연결을 60초 동안 유지하므로, 이때는 마지막 요청 후 약 120초에 종료합니다.
    - `autoDispose: true` 액션으로 기동된 서비스는 app-core의 자동 종료 타이머(약 30초)가 먼저 끝냅니다. 이 경로에서는 `svc_idle_exit`가 남지 않습니다.
    - 워커가 이벤트 대기(poll) 상태가 아니면 처리 중으로 보아 종료하지 않으며, 새 요청은 타이머를 다시 시작합니다.
    - 다음 요청이 rpc-port에 연결하면 AMD가 Service를 다시 기동합니다.
    - 시간은 생성자 인자 또는 환경 변수 `ACTION_SERVICE_IDLE_TIMEOUT_MS`(밀리초, `0`은 종료 안 함)로 바꿉니다.
    - 핸들러가 다른 스레드에 맡긴 작업은 감지하지 못합니다. 현재 핸들러는 모두 콜백 안에서 끝납니다.
- **보안**: 브리지 호출자 검증은 5장을 참고하세요.
- 상세 검증: [Opus 리뷰·tizen-core 보고서](../verification/opus-review-and-tizen-core.md)

---

## 7. 카탈로그 RPK (`catalog-rpk/`)

`#366301`(`00a7f38`)이 반영된 `default-actions/` 스키마를 저장소 내부 `catalog-rpk/`에서 재현 가능하게 플랫폼 서명 RPK(`org.tizen.action-catalog`)로 패키징·설치합니다.

---

## 8. 앱/플러그인 디렉터리 규칙

모든 앱·플러그인은 역할별 서브 디렉터리로 모듈화되어 있으며 `actionc` 생성 코드는 절대 수동 편집하지 않습니다.

```text
apps/<app>/
├── CMakeLists.txt
├── tizen-manifest.xml.in
├── gen/                # 도메인 TIDL의 actionc 자동 생성 (수동 편집 금지)
├── res/                # 동봉 plugin / appControl .action 스키마
├── src/
│   ├── model/          # SQLite WAL 도메인 모델 (호스트 GTest 대상)
│   ├── ui/             # DaliApplication + One UI 화면
│   ├── provider/       # TIDL FG/BG 프로바이더 어댑터
│   ├── service/        # ServiceAppBase 진입점
│   └── plugin/         # .so C ABI 진입점 및 브리지 핸들러
└── tests/              # GTest 단위 테스트
```
