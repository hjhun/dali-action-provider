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
  UI <-->|SQLite WAL + inotify| DB[("공유 state.db<br/>(/opt/usr/home/owner/apps_rw/<pkgid>/data/)")]
  SVC <-->|SQLite WAL| DB
  UI --> OneUI["shared/oneui-dali<br/>토큰 · 반응형 Breakpoint · 공통 컴포넌트"]
```

- **모듈 경계**:
  - `shared/oneui-dali`: Samsung One UI 6/7 디자인 토큰, 반응형 브레이크포인트, 공통 컴포넌트(`OneUiScaffold`, `OneUiCard`, `OneUiListItem`, `OneUiSearchBar`, `OneUiEmptyState`)
  - `shared/action-common`: `OneUiAppBase`(`DaliApplication` 상속), `Common_View` 3종 자동 레지스트리(`AnnotatedViewRegistry`), SQLite WAL `StateStore` 및 `inotify` 변경 감지기(`StateWatcher`)
  - `shared/service-common`: `ServiceAppBase`(`service_app_main` C++ 래퍼), Option A `rpc-port` 플러그인 브리지 서버(`PluginBridgeServer`)
  - `shared/plugin-common`: 플러그인 `.so` C ABI 래퍼(`ExecutePluginAction`), Option A `rpc-port` 플러그인 브리지 클라이언트(`ForwardPluginAction`)
- **정적/동적 링크 정책**:
  - TPK 자립성을 보장하기 위해 `shared/{oneui-dali,action-common,service-common}`은 **정적 라이브러리(`.a`)**로 링크합니다.
  - `plugin-actions` 모듈만 동적 공유 라이브러리(`.so`)로 TPK 또는 전용 RPK의 `lib/`에 패키징합니다.

---

## 2. Samsung One UI 디자인 시스템 & 반응형 레이아웃

### 2.1 디자인 토큰 (`OneUiTokens`)
- **테마**: Light / Dark 모드 지원(앱 도메인 특성에 따라 미디어·홈·게이밍·프레젠테이션·멀티뷰·스마트뷰는 Dark One UI, 설정·생산성·시스템·보안·계정은 Light One UI 중심 적용).
- **형태·간격**: 8dp 그리드 기반, 카드 `24dp` 라운드 코너, 버튼/필 `20dp` 라운드 코너, 다이얼로그/오버레이 `28dp` 라운드 코너.
- **타이포그래피**: Display / Title / Headline / Body / Caption 스케일 계층화.
- **고대비 미터 바**: 다크/라이트 배경 모두에서 선명하게 시인되도록 `ProgressBar` 대신 중첩 `StackLayout` 트랙·필 기반 고대비 바 미터(예: `System`, `ScreenShare`, `Browser`)를 사용합니다.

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
- **Service 앱 (`<service-application>`, `<pkgid>.service`)**:
  - `allowedBackground: true` 액션(총 107개)을 창 기동 없이 백그라운드에서 전담 처리합니다.
  - `org.tizen.dali.context`는 UI 앱이 없는 **순수 Service TPK**로 4개 BG TIDL 액션과 4개 플러그인 액션을 전담합니다.
- **메타데이터 분리**:
  - 각 TPK의 `tizen-manifest.xml.in`에서 `<ui-application>`과 `<service-application>`의 `http://tizen.org/metadata/action/provider` 선언을 엄격히 분리해 `action-tool` 라우팅 시 UI 불필요 기동을 방지합니다.

---

## 4. SQLite WAL + `inotify` 실시간 상태 동기화

- 동일 TPK 내 `<ui-application>`과 `<service-application>`은 패키지 공유 데이터 디렉터리(`/opt/usr/home/owner/apps_rw/<pkgid>/data/state.db`)를 단일 진실 공급원(SSOT)으로 공유합니다.
- **동시성 및 무결성**:
  - SQLite `WAL` 모드, `synchronous=NORMAL`, `busy_timeout=5000`을 활성화합니다.
  - 모든 상태 변경은 `BEGIN IMMEDIATE ... COMMIT` 트랜잭션(`StateStore::RunInTransaction`)으로 수행되며 실패 시 자동 롤백됩니다.
  - 모든 도메인 모델은 SQL 인젝션 방지를 위해 `sqlite3_prepare_v2` 파라미터 바인딩을 사용합니다.
- **실시간 UI 갱신**:
  - `StateWatcher`가 Linux `inotify`로 `state.db` 디렉터리를 감시(종료 시 stop pipe 사용)합니다.
  - 외부 프로세스(Service 또는 Plugin 브리지 경유 변경)의 커밋이 감지되면 `g_idle_add`를 통해 DALi 메인 스레드로 안전하게 위임하여 UI를 갱신합니다.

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

### 독립 RPK 플러그인 (3종)
UI/Service 앱이 없는 `plugin-actions` 3개 카테고리(`App`, `Control`, `Screen`)는 1:1 카테고리 RPK로 패키징됩니다.
- `org.tizen.dali.plugin.app` (`11`개): 앱 조회/스토어/실행/종료 — **시스템 데몬 및 서비스 보호 가드** 내장(`org.tizen.homescreen` 등 종료 거부)
- `org.tizen.dali.plugin.control` (`2`개): `PowerOn`/`PowerOff` — **안전 시뮬레이션 상태만 변경**(실제 VM/기기 전원 종료·재부팅 금지)
- `org.tizen.dali.plugin.screen` (`1`개): `Analyze` — 구조화된 화면 분석 결과(`content_type`, `description`, `error`) 반환

---

## 6. 카탈로그 RPK (`catalog-rpk/`)

`#366301`(`00a7f38`)이 반영된 `default-actions/` 스키마를 저장소 내부 `catalog-rpk/`에서 재현 가능하게 플랫폼 서명 RPK(`org.tizen.action-framework.default-actions.w0`)로 패키징·설치합니다.

---

## 7. 앱/플러그인 디렉터리 규칙

모든 앱·플러그인은 역할별 서브 디렉터리로 모듈화되어 있으며 `actionc` 생성 코드는 절대 수동 편집하지 않습니다.

```text
apps/<app>/
├── CMakeLists.txt
├── tizen-manifest.xml.in
├── gen/                # actionc 자동 생성 (수동 편집 금지)
├── res/                # 동봉 plugin / appControl .action 스키마
├── src/
│   ├── model/          # SQLite WAL 도메인 모델 (호스트 GTest 대상)
│   ├── ui/             # DaliApplication + One UI 화면
│   ├── provider/       # TIDL FG/BG 및 Common_View 프로바이더 어댑터
│   ├── service/        # ServiceAppBase 진입점
│   └── plugin/         # .so C ABI 진입점 및 브리지 핸들러
└── tests/              # GTest 단위 테스트
```
