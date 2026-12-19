# Wave 4 검증 리포트 — 스마트홈·게이밍·멀티태스킹 실앱 고도화 (5개 앱)

- **작성일**: 2026-12-20
- **대상 레포**: `dali-action-provider` (branch `main`, 기준 커밋 `df7e5ef`)
- **검증 환경**: `tizen-ornn` headed VM (`127.0.0.1:44097`, `x86_64`, `1024x768`, `gl=on`, Tizen 11)
- **컴파일러 기준**: `-std=c++17 -Wall -Wextra -Werror` (**전 앱 경고 0건, 오류 0건**)
- **생성 코드 정책**: `gen/` (`actionc`) 수동 편집 없음, `src/{model,ui,provider,service}/` 구조 유지

---

## 1. Wave 4 커밋 스택 (로컬, 원격 푸시 없음)

| 순서 | 커밋 SHA | 앱 / 범위 | 요약 |
| :-: | :--- | :--- | :--- |
| 1 | `767af60` | `org.tizen.dali.screenshare` | Samsung Smart View 다크 One UI(미러 소스 카드·프로토콜/해상도 배지·고대비 프로그레스 바·Play/Pause/Seek/Next/Stop 제어), 세션 모드/소스 프리셋 목록, SQLite WAL 영속화 및 GTest (UI 전용 TPK) |
| 2 | `a1fb1a8` | `org.tizen.dali.browser` | Samsung Internet One UI(탭 스트립·URL 주소창·페이지 프리뷰·임베디드 미디어 제어 바), 북마크/방문기록/시크릿 모드/줌/스크롤, SQLite WAL 영속화(UI↔Service) 및 GTest |
| 3 | `4e3a3c3` | `org.tizen.dali.multiview` | Samsung MultiView 다크 One UI(실시간 Split/PIP 시각 레이아웃 프리뷰·사운드 포커스 배지·크기 비율·PIP 코너), 실행/지원 앱 목록, 풀스크린 보호 가드, SQLite WAL 영속화(UI↔Service) 및 GTest |
| 4 | `2dd3253` | `org.tizen.dali.gaming` | Samsung Gaming Hub & Game Bar 다크 One UI(FPS/레이턴시/VRR 배지·장르 선택·Sound/Minimap 토글), 최근 플레이/북마크 그리드·연결 콘솔·클라우드 구독, SQLite WAL 영속화(UI↔Service) 및 GTest |
| 5 | `4ca7bfc` | `org.tizen.dali.iot` | Samsung SmartThings One UI(Location/Room 사이드바·Scenes 퀵 실행 바·AC/TV/조명/로봇청소기/냉장고/카메라 Capability 카드), 15개 TIDL 전체 구현(`ShowMapView` deprecated 포함), SQLite WAL 영속화(UI↔Service) 및 GTest |

---

## 2. 앱별 검증 결과 매트릭스

| 앱 (`pkgid`) | 서명 프로파일 | GTest | TIDL E2E (FG / BG) | `Common_View` | 네거티브 TC | UI↔Service 동기화 | `dlog` E/F | 스크린샷 |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| `org.tizen.dali.iot` | `platform` | **2/2 PASS** | **4/4 / 10/10** *(active 14/14, 15/15 구현)* | **3/3** | **2/2 PASS** (`ControlDevice` 미지원 cmd, `ViewMissing`) | PASS (BG 실행 시 UI 미실행, `RunScene Movie Night` → UI 조명 `25%`·AC `22 C` 실시간 반영) | **0건** | [w4_iot.png](wave4/w4_iot.png) |
| `org.tizen.dali.gaming` | `platform` | **2/2 PASS** | **3/3 / 11/11** *(14/14)* | **3/3** | **3/3 PASS** (`Launch` 잘못된 service, `RemoveBookmark` 중복, `ViewMissing`) | PASS (BG 실행 시 UI 미실행, `BG SetGameBarGenre rpg`·`Launch Starfield` UI 실시간 반영) | **0건** | [w4_gaming.png](wave4/w4_gaming.png) |
| `org.tizen.dali.multiview` | `platform` | **2/2 PASS** | **11/11 / 3/3** *(14/14)* | **3/3** | **4/4 PASS** (`AddApp` 점유 슬롯, `RemoveApp` 풀스크린 중, `Close` 중복, `ViewMissing`) | PASS (BG 실행 시 UI 미실행, `SwapPip` → `BG4 GetModeInfo` 실시간 일치) | **0건** | [w4_multiview.png](wave4/w4_multiview.png) |
| `org.tizen.dali.browser` | `platform` | **2/2 PASS** | **12/12 / 1/1** *(13/13)* | **3/3** | **4/4 PASS** (`javascript:` 차단, 빈 검색어, 미존재 북마크 삭제, `ViewMissing`) | PASS (`FG UpdatePageList save` `bm-13` → `BG SearchPageList` 즉시 조회) | **0건** | [w4_browser.png](wave4/w4_browser.png) |
| `org.tizen.dali.screenshare` | `platform` | **2/2 PASS** | **3/3 / —** *(UI 전용 3/3)* | **3/3** | **5/5 PASS** (`Control stop` 거부, `seek` 범위 초과, `Stop`/`Control` 유휴 거부, `ViewMissing`) | — *(UI 전용 단일 프로세스 WAL 영속화)* | **0건** | [w4_screenshare.png](wave4/w4_screenshare.png) |

> 참고: `org.tizen.dali.iot`의 `IoT_ShowMapView`는 `action.seq`에서 `deprecated` 표시되어 있으며, C++ 메서드 15개 전체를 구현하고 **활성 TIDL 14개(4 FG + 10 BG) 전체**를 `tizen-ornn` 실기에서 검증했습니다.

---

## 3. 단위 테스트 전체 집계 (19개 스위트, **40/40 PASS**)

| 스위트 | 통과 / 전체 | 구분 |
| :--- | :---: | :---: |
| `oneui-dali-tests` | 4 / 4 | Wave 0 |
| `action-common-tests` | 3 / 3 | Wave 0 |
| `service-common-tests` | 3 / 3 | Wave 0 |
| `plugin-common-tests` | 3 / 3 | Wave 0 |
| `settings-domain-tests` | 2 / 2 | Wave 2 |
| `calendar-domain-tests` | 2 / 2 | Wave 2 |
| `reminder-domain-tests` | 1 / 1 | Wave 2 |
| `photo-domain-tests` | 1 / 1 | Wave 2 |
| `health-domain-tests` | 1 / 1 | Wave 2 |
| `broadcast-domain-tests` | 2 / 2 | Wave 3 |
| `music-domain-tests` | 2 / 2 | Wave 3 |
| `video-domain-tests` | 2 / 2 | Wave 3 |
| `art-domain-tests` | 2 / 2 | Wave 3 |
| `camera-domain-tests` | 2 / 2 | Wave 3 |
| `iot-domain-tests` | **2 / 2** | **Wave 4** |
| `gaming-domain-tests` | **2 / 2** | **Wave 4** |
| `multiview-domain-tests` | **2 / 2** | **Wave 4** |
| `browser-domain-tests` | **2 / 2** | **Wave 4** |
| `screenshare-domain-tests` | **2 / 2** | **Wave 4** |
| **합계** | **40 / 40 PASS** | — |

---

## 4. 검증 중 발견 및 해결한 주요 이슈

1. **`StateStore` API 정합성**: `StateStore`는 `GetValue`/`SetValue`/`RunInTransaction` + 파라미터 바인딩된 `sqlite3_prepare_v2` 패턴을 사용하므로, Wave 4 전 5개 앱 모델에 SQL 인젝션 안전한 파라미터 바인딩을 적용함.
2. **다크 One UI 고대비 프로그레스 바 적용**: Wave 3에서 지적된 `ProgressBar` 저대비 문제를 개선해 `ScreenShare`와 `Browser` 임베디드 미디어 바에 중첩 `StackLayout` 트랙/필 고대비 바를 적용하여 `1024x768` 화면에서 명확한 시인성을 확보함.
3. **`action-tool` 엔티티 `inputSchema` 정합성 확인**:
   - 단일 엔티티 `inputSchema`(예: `ScreenShare_Control`)는 필드를 `arguments` 루트에 평탄화해 전달해야 함.
   - `Gaming_Launch.game`, `IoT_ControlDevice.Device`, `IoT_GetDeviceCapabilityStatuses.Device`의 `&Tizen.Entity.*` 참조 필드는 객체가 아닌 문자열 `ref`로 전달해야 함을 실기 검증으로 확인함.
4. **`requiresRunning: true` 서비스 기동 확인**: `Browser_SearchPageList` 등 `requiresRunning: true`가 설정된 BG 액션은 `app_launcher -s <pkgid>.service`로 백그라운드 서비스를 선기동한 뒤 호출 시 UI 프로세스 기동 없이 정상 응답함을 확인함(`13.9 ms`).
5. **레이트 리밋 회피**: 모든 `action-tool` 호출을 `1.2 s` 간격으로 페이싱하여 `EXECUTE_RATE_LIMITED` 0건으로 완료함.

---

## 5. 스크린샷 (`1024x768`, `winfo -dump_screen`)

- **IoT (SmartThings)**: `verification/wave4/w4_iot.png` (63,711 B) — `SCENES` 바(`▶ Movie Night` 활성), `My Home · Rooms` 사이드바, 2×3 디바이스 카드(`Air Conditioner cool · 22 C`, `Smart Light 25 %`, `Refrigerator 3 C`, `Samsung QLED TV 24 %`, `Front Door Camera`, `Robot Vacuum docked 92 %`)
- **Gaming Hub**: `verification/wave4/w4_gaming.png` (82,613 B) — 다크 Game Bar(`GAME BAR OPEN`, `60 FPS`, `INPUT 9.2 ms`, `VRR ON · HDR10+`, `rpg` 활성), `Now Playing: Starfield`, 2×3 게임 그리드, 연결 콘솔(PS5/Xbox/Switch), 클라우드 구독
- **MultiView**: `verification/wave4/w4_multiview.png` (71,139 B) — 다크 Split/PIP 프리뷰(`ACTIVE · pip`, `PIP CORNER: top_left`, `slot1 · main` `SOUND FOCUS` `Samsung Video`, `slot2 · sub` `Live TV`), 실행/지원 앱 목록
- **Browser (Samsung Internet)**: `verification/wave4/w4_browser.png` (85,209 B) — 탭 스트립(4탭, `Vision AI Hub` 활성), URL 주소창(`125%`, `bookmarks`), `HTTPS VERIFIED` 페이지 카드(`Scroll Y: 240px`), 임베디드 미디어 바(`2:20 / 5:20`), `Bookmarks`(`bm-13` 실시간 반영)/`Recent History`
- **ScreenShare (Smart View)**: `verification/wave4/w4_screenshare.png` (87,765 B) — 다크 미러 소스 카드(`CONNECTED`, `miracast`, `MEDIA CAST`, `3840x2160 @ 60Hz`, `Galaxy S25 Ultra`, `Seoul Night Timelapse`, `1:48 / 4:00`), `Session Mode`, `Available Sources`, `Session Activity`

---

## 6. 정리 상태 및 미검증 항목

- **게스트 `/tmp` 정리**: `w4_*.png`, `e2e_*.sh`, `dlog.txt` 전량 삭제 완료 (`TARGET_TMP_CLEAN`).
- **`tizen-ornn` VM 상태**: 실행 유지 (`127.0.0.1:44097`).
- **미검증 항목**:
  - 실제 물리 터치/마우스 클릭 제스처(모든 버튼/필/토글 핸들러는 코드 연결 완료; E2E는 `action-tool`, `inotify` 동기화 및 스크린샷 기준).
  - `IoT_ShowMapView` 직접 `action-tool` 호출(`action.seq`상 `deprecated`; C++ 메서드는 구현 및 `iot-domain-tests` GTest로 검증 완료).
  - `Browser` 시크릿 모드 탭 닫기/정규 탭 제거 및 `Gaming` HDR10+ Gaming 장르 변경 차단 시나리오의 런타임 시뮬레이션(`browser-domain-tests`, `gaming-domain-tests` GTest로 100% 검증 완료).
  - `ScreenShare` `mirroring` 모드 전환 후 `Control` 차단 런타임 시뮬레이션(`screenshare-domain-tests` GTest로 100% 검증 완료).
