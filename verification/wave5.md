# Wave 5 검증 보고서 — 시스템·계정·프로필·컨텍스트·홈·프레젠테이션·보안 및 독립 Plugin RPK (7 TPK + 3 RPK)

- **작성일**: 2026-12-20
- **대상 레포**: `dali-action-provider` (branch `main`, 기준 커밋 `6e34571`)
- **검증 환경**: `tizen-ornn` headed VM (`127.0.0.1:44097`, `x86_64`, `1024x768`, `gl=on`, Tizen 11)
- **컴파일러 기준**: `-std=c++17 -Wall -Wextra -Werror` (**경고 0건, 오류 0건**)
- **생성 코드 정책**: `gen/` (`actionc`) 수동 편집 없음, `src/{model,ui,provider,service,plugin}/` 구조 유지

---

## 1. Wave 5 커밋 스택 (로컬, 원격 푸시 없음)

| 순서 | 커밋 SHA | 패키지 / 범위 | 요약 |
| :-: | :--- | :--- | :--- |
| 1 | `da2bd85` | `org.tizen.dali.system` | Sound & Volume Mixer One UI(Master/BT/WiFi/AV Receiver/USB 고대비 바 미터·Mute 스위치), 6 TIDL(5 FG + 1 BG), 12 Plugin(`.so` 2종, `dali.plugin.bridge`), SQLite WAL 영속화 및 GTest |
| 2 | `c5a1adb` | `org.tizen.dali.appaccount` | Samsung Account & Subscription One UI(프로필 헤더, 4개 프로필 전환 그리드, 구독 플랜 목록), 4 TIDL(1 FG + 3 BG), SQLite WAL 영속화 및 GTest |
| 3 | `aec34cd` | `org.tizen.dali.profile` | User Profiles One UI(활성 히어로 카드, Family/Kids/Guest 카드, `list`/`manage`/`info` 라우팅), 4 TIDL(1 FG + 3 BG), SQLite WAL 영속화 및 GTest |
| 4 | `90f7513` | `org.tizen.dali.context` | **순수 Service TPK** — ContextEngine 카탈로그/이력/민감 컨텍스트/날씨 서비스(4 BG TIDL + `GetEventCatalog`/`Subscribe`) + 4 Plugin(`.so`, `dali.plugin.bridge`), SQLite WAL 영속화 및 GTest |
| 5 | `a6574b1` | `org.tizen.dali.home` | One UI Home Launcher(Dark One UI, `recommend`/`live`/`game`/`art`/`lifestyle`/`apps` 6개 탭 및 빠른 위젯 그리드), 2 FG TIDL, SQLite WAL 영속화 및 GTest |
| 6 | `2b7151a` | `org.tizen.dali.presentation` | Presentation Overlay One UI(활성 넛지 카드, `Text`/`Image` 콘텐츠 및 액션 칩, 최근 넛지 이력), 1 FG TIDL, SQLite WAL 영속화 및 GTest |
| 7 | `e81d963` | `org.tizen.dali.securitycenter` | Samsung Knox Security Center One UI(보안 상태 히어로, 카메라/마이크 권한 스위치, EDP/백서/버그바운티 패널), 6 `appControl` 및 GTest |
| 8 | `393ce5c` | `plugins/{app,control,screen}` | 독립 Plugin RPK 3종 — `plugin.app`(11개, 시스템 데몬 보호 가드), `plugin.control`(2개, 안전 시뮬레이션 전원 상태 전용), `plugin.screen`(1개, 구조화 화면 분석) 및 GTest 3종 |

---

## 2. 패키지별 검증 결과 매트릭스 (10개 패키지)

| 패키지 (`pkgid`) | 서명 | GTest | TIDL E2E (FG / BG) | Plugin / AppCtrl | `Common_View` | 네거티브 TC | UI↔Service↔Plugin 동기화 | `dlog` E/F | 스크린샷 |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| `org.tizen.dali.system` | `platform` | **2/2 PASS** | **5/5 / 1/1** | **12/12 Plugin** | **3/3** | **4/4 PASS** (누락 `level`, `step=0`, `step=-3`, 미존재 View) | PASS (BG/12개 Plugin 호출 중 UI 미기동, `BT=75%`/`WiFi=60%`/`Master=65%` 화면·BG 실시간 일치) | **0건** | [w5_system.png](wave5/w5_system.png) |
| `org.tizen.dali.appaccount` | `platform` | **1/1 PASS** | **1/1 / 3/3** | — | **3/3** | **2/2 PASS** (미존재 프로필, 미존재 View) | PASS (`FG SwitchProfile Sarah` → `BG Get` 즉시 반영) | **0건** | [w5_appaccount.png](wave5/w5_appaccount.png) |
| `org.tizen.dali.profile` | `platform` | **1/1 PASS** | **1/1 / 3/3** | — | **3/3** | **2/2 PASS** (미존재 프로필 `Ghost`, 잘못된 `Name` enum `bogus`) | PASS (`BG SwitchProfile Family` → UI 히어로 `Family` 반영, `GoToScreen` `manage`/`info` PASS) | **0건** | [w5_profile.png](wave5/w5_profile.png) |
| `org.tizen.dali.context` | `platform` | **2/2 PASS** | **— / 4/4** | **4/4 Plugin** | — *(순수 SVC)* | **1/1 PASS** (`count=0` `invalid_argument`) | PASS (`dali.plugin.bridge` 경유 동일 SQLite WAL 조회) | **0건** | — *(UI 없음)* |
| `org.tizen.dali.home` | `platform` | **1/1 PASS** | **2/2 / —** | — | **3/3** | **1/1 PASS** (잘못된 `Page` enum `bogus`) | — *(UI 전용 단일 WAL)* | **0건** | [w5_home.png](wave5/w5_home.png) |
| `org.tizen.dali.presentation` | `platform` | **1/1 PASS** | **1/1 / —** | — | **3/3** | **1/1 PASS** (빈 `Contents` 거부) | — *(UI 전용 단일 WAL)* | **0건** | [w5_presentation.png](wave5/w5_presentation.png) |
| `org.tizen.dali.securitycenter` | `platform` | **1/1 PASS** | — | **6/6 AppControl** (`launch_app`) | **3/3** | **1/1 PASS** (미존재 View) | — *(UI 전용 단일 WAL, 패널 전환 실시간 확인)* | **0건** | [w5_securitycenter.png](wave5/w5_securitycenter.png) |
| `org.tizen.dali.plugin.app` | `platform` | **1/1 PASS** | — | **11/11 Plugin** | — | **1/1 PASS** (`Terminate org.tizen.homescreen` 거부) | — *(독립 RPK)* | **0건** | — |
| `org.tizen.dali.plugin.control` | `platform` | **1/1 PASS** | — | **2/2 Plugin** *(안전 시뮬레이션)* | — | *(미지원 액션 GTest 검증)* | — *(VM 생존 확인: `up 12:50`)* | **0건** | — |
| `org.tizen.dali.plugin.screen` | `platform` | **1/1 PASS** | — | **1/1 Plugin** | — | **1/1 PASS** (빈 `prompt` `minLength` 거부) | — *(독립 RPK)* | **0건** | — |

---

## 3. E2E 실기 검증 중 발견·수정한 카탈로그 스키마 정합성 이슈

1. **`Dali::Ui::Switch` 시그널 API**: `SelectionChangedSignal`의 콜백 시그니처 `(View, bool, InputEvent)`로 `System`과 `SecurityCenter` UI를 수정해 경고 0건 빌드.
2. **`Profile_GoToScreen` (`Tizen.Entity.ProfileScreen`) enum**: 초기 추정(`switch`/`parental`)을 실제 카탈로그 enum(`list`, `manage`, `info`)으로 수정·재빌드·재검증 PASS.
3. **`Home_GetCurrentPage` / `Home_SwitchPage` (`Tizen.Entity.HomePage`) enum**: 초기 추정(`home`/`media`)으로 발생하던 `-32002 Invalid provider output` 및 enum 오류를 실제 카탈로그 enum(`recommend`, `live`, `game`, `art`, `lifestyle`, `apps`)으로 수정·재빌드·재검증 PASS.
4. **`Presentation_ShowNudge` (`Tizen.Entity.Nudge`) 스키마**: `arguments.nudge` 래퍼 및 `Contents[].Type` enum(`Text`, `Image`)으로 실기 호출 검증 PASS(`9.255 ms`).
5. **`plugin.app` 스키마 정합성**:
   - `App_ListRunning`: `state` enum `"running"` → `"service"`
   - `App_Get` / `App_List`: `installed_from` `"preload"` → `"platform"`, `runs_as_id: null`, 비실행 시 `pid`/`state: null`
   - `App_Launch`: `action` `"simulated_launch"` → `"launched"`
   - `App_FindStoreApps`: `query` 배열 입력(`["netflix"]`) 지원
   수정 후 **11/11 Plugin 전수 PASS**.
6. **`SecurityCenter` `AppControl` 호출 경로**: `tizen-ornn`에는 `app_control` CLI가 없으므로 `/usr/bin/launch_app`으로 6개 `AppControl`을 모두 호출해 로그(`ok=1`) 및 패널 전환(`camera` + `YouTube`) 스크린샷 확인 완료.
7. **안전 가드**:
   - `org.tizen.dali.plugin.control`은 **시뮬레이션 전원 상태만 변경**하며 `tizen-ornn` VM 전원/재부팅을 절대 호출하지 않음(`PowerOff`→`PowerOn` 후 `VM_STILL_ALIVE` 확인).
   - `org.tizen.dali.plugin.app`은 `org.tizen.homescreen` 및 `service` 앱 종료 요청을 명시적으로 거부함.

---

## 4. 스크린샷 (`1024x768`, `winfo -dump_screen`)

| 앱 | 파일 경로 | 크기 | 확인 내용 |
| :--- | :--- | :---: | :--- |
| `System` | [w5_system.png](wave5/w5_system.png) | 48,832 B | 다크 Master TV `65%` 히어로 바, 2×2 출력 카드(`BT 75%`, `WiFi 60%`, `AV Receiver 50%`, `USB 28%`) 고대비 미터·Mute 스위치 |
| `AppAccount` | [w5_appaccount.png](wave5/w5_appaccount.png) | 60,502 B | Samsung Account 헤더(`Sarah`, `Premium 4K HDR`), 2×2 프로필 카드, 구독 플랜 4종 목록 |
| `Profile` | [w5_profile.png](wave5/w5_profile.png) | 47,459 B | `Family` 활성 히어로 카드, `Minho`/`Family`/`Kids`/`Guest` 4열 프로필 카드, `Profiles`/`Manage`/`Info` 탭 |
| `Home` | [w5_home.png](wave5/w5_home.png) | 43,404 B | 다크 One UI `Game` 탭 활성, 에메랄드 히어로 `"Welcome to Game"`, 2×2 빠른 위젯 카드 |
| `Presentation` | [w5_presentation.png](wave5/w5_presentation.png) | 39,356 B | 라이브 `Night Cinema Mode` 넛지 카드(`Text`/`Image` 항목), 최근 넛지 이력 2건 |
| `SecurityCenter` | [w5_securitycenter.png](wave5/w5_securitycenter.png) | 50,921 B | Knox Security `100%` 히어로, `Camera` 권한 패널(`YouTube ★ Selected`) 및 스위치 목록 |

---

## 5. 정리 상태 및 미검증 항목

- **게스트 `/tmp` 정리**: `/tmp/w5_*.png`, `/tmp/e2e_*.sh`, `/tmp/dlog.txt` 삭제 완료 (`TARGET_TMP_CLEAN`).
- **`tizen-ornn` VM**: 실행 유지 (`127.0.0.1:44097`).
- **미검증 항목**: 물리 터치/마우스 클릭 제스처(모든 버튼/스위치 시그널 연결 완료; E2E는 `action-tool`, `launch_app`, `inotify` 동기화 및 스크린샷 기준).
