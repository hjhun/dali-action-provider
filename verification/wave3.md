# Wave 3 검증 리포트 — 미디어·엔터테인먼트 실앱 고도화 (5개 앱)

- **작성일**: 2026-12-20
- **대상 레포**: `dali-action-provider` (branch `main`, 기준 커밋 `957a534`)
- **검증 환경**: `tizen-ornn` headed VM (`127.0.0.1:44097`, `x86_64`, `1024x768`, `gl=on`, Tizen 11)
- **컴파일러 기준**: `-std=c++17 -Wall -Wextra -Werror` (**전 앱 경고 0건, 오류 0건**)
- **생성 코드 정책**: `gen/` (`actionc`) 수동 편집 없음, `src/{model,ui,provider,service,plugin}/` 구조 유지

---

## 1. Wave 3 커밋 스택 (로컬, 원격 푸시 없음)

| 순서 | 커밋 SHA | 앱 / 범위 | 요약 |
| :-: | :--- | :--- | :--- |
| 1 | `9a43e70` | `org.tizen.dali.camera` | 다크 One UI Camera 뷰파인더(mode/flash/timer/zoom 배지·레티클), AI 장면 분석(`AnalyzeView`) 카드, 셔터 캡처 카운터·필름스트립, SQLite WAL 상태/캡처 영속화 및 GTest |
| 2 | `3513918` | `org.tizen.dali.art` | Samsung The Frame Art Store One UI(매트 프레임·작품 캔버스), Gallery/Favorites/Matte 탭, `Art_Search` Plugin `.so` (`dali.plugin.bridge` 연동), SQLite WAL 영속화 및 GTest |
| 3 | `9e618e8` | `org.tizen.dali.video` | 다크 Samsung Video One UI 플레이어(전송 제어·`ProgressBar`·자막/배속), Series/Episodes·Watchlist·Details 탭, Plugin `.so` 4종(`Content_{Find,ListPrograms,Play}`, `Media_PlayVideo`), SQLite WAL 영속화 및 GTest |
| 4 | `3a966c7` | `org.tizen.dali.music` | 다크 Samsung Music One UI 플레이어(Now Playing 히어로·`ProgressBar`·Play/Pause/Next/Prev/Shuffle/Repeat/Like), Queue/Playlists/Library/Podcasts 탭, 라디오 스테이션, SQLite WAL 영속화 및 GTest |
| 5 | `743bdc5` | `org.tizen.dali.broadcast` | 다크 Live TV/Broadcast One UI(라이브 배너·PVR REC/Timeshift 표시), Channels & EPG/Favorites/Reservations/Deleted 탭, 31개 TIDL 메서드 전체 구현 + Plugin `.so` 17종(`dali.plugin.bridge`), SQLite WAL 영속화 및 GTest |

---

## 2. 앱별 검증 결과 매트릭스

| 앱 (`pkgid`) | 서명 프로파일 | GTest | TIDL E2E (FG / BG) | Plugin `.so` | `Common_View` | 네거티브 TC | UI↔Service↔Plugin 동기화 | `dlog` E/F | 스크린샷 |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| `org.tizen.dali.broadcast` | `platform` | **2/2 PASS** | **12/12 / 2/2** *(active 14/14, 31/31 구현)* | **17/17 PASS** | **3/3** | **3/3 PASS** (`DeletePvrRecording` 미존재, `SetSource` 잘못된 소스[GTest], `ViewMissing`) | PASS (BG/Plugin 호출 시 UI 미실행, `PLG17 RestoreAll` 및 PVR REC/Timeshift UI 실시간 반영) | **0건** | [w3_broadcast.png](wave3/w3_broadcast.png) |
| `org.tizen.dali.music` | `platform` | **2/2 PASS** | **4/4 / 22/22** *(26/26)* | — | **3/3** | **3/3 PASS** (`Control` 잘못된 op enum, `PlayFile` path traversal, `ViewMissing`) | PASS (`BG Seek 78` → UI `1:18` 실시간 반영) | **0건** | [w3_music.png](wave3/w3_music.png) |
| `org.tizen.dali.video` | `platform` | **2/2 PASS** | **7/7 / 8/8** *(15/15)* | **4/4 PASS** | **3/3** | **3/3 PASS** (`Media_PlayVideo` traversal, `PlayFile` traversal, `ViewMissing`) | PASS (`BG`+`Plugin` → UI 실시간 반영, Series/Episodes `ref` 체이닝) | **0건** | [w3_video.png](wave3/w3_video.png) |
| `org.tizen.dali.art` | `platform` | **2/2 PASS** | **3/3 / 3/3** *(6/6)* | **1/1 PASS** | **3/3** | **3/3 PASS** (`ShowCustom` traversal, `RemoveFromFavorites` 비즐겨찾기, `ViewMissing`) | PASS (`Plugin Art_Search` → `Show(ref)` → `RemoveFromFavorites(ref)` 실시간 반영) | **0건** | [w3_art.png](wave3/w3_art.png) |
| `org.tizen.dali.camera` | `platform` | **2/2 PASS** | **2/2 / 1/1** *(3/3)* | — | **3/3** | **1/1 PASS** (`ViewMissing`; 셔터 닫힘/전원 꺼짐/모듈 분리 차단은 GTest 검증) | PASS (`TakePhoto`/`AnalyzeView` → 캡처 #4·분석 #2 실시간 반영, BG 시 UI 미실행) | **0건** | [w3_camera.png](wave3/w3_camera.png) |

> 참고: `org.tizen.dali.broadcast`의 31개 TIDL 중 17개는 `action.seq`에서 `deprecated` 표시되어 있으며, C++ 메서드 31개는 모두 구현되었고 대응하는 **Plugin `.so` 17종 전체**와 **활성 TIDL 14종(12 FG + 2 BG) 전체**를 `tizen-ornn` 실기에서 검증했습니다.

---

## 3. 단위 테스트 전체 집계 (14개 스위트, **30/30 PASS**)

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
| `broadcast-domain-tests` | **2 / 2** | **Wave 3** |
| `music-domain-tests` | **2 / 2** | **Wave 3** |
| `video-domain-tests` | **2 / 2** | **Wave 3** |
| `art-domain-tests` | **2 / 2** | **Wave 3** |
| `camera-domain-tests` | **2 / 2** | **Wave 3** |
| **합계** | **30 / 30 PASS** | — |

---

## 4. 검증 중 발견 및 해결한 주요 이슈

1. **`camera`/`art`/`broadcast` `platform` 서명 요구사항 확인**: `libtizen-action-plugin.so`가 `Tv_Tizen.Action.Camera_TakePhoto` 등의 프로바이더 등록 시 `platform` 서명 레벨을 요구함에 따라(`partner` 거부), Wave 3 전 5개 앱을 `action-provider-test-platform` 프로파일로 서명하여 설치·검증 완료함.
2. **엔티티 참조(`ref`) 기반 `action-tool` 스키마 정합성 검증**: `Art_Show`(`artwork`), `Art_AddToFavorites`/`RemoveFromFavorites`(`ref`), `Video_GetSeriesEpisodes`(`ref`), `Music_GetPodcastEpisodes`(`show`), `Music_AddToLibrary`/`Queue`(`item`), `Broadcast_SetSource`(`ref`) 등 모든 참조 체이닝 호출을 실제 반환된 불투명 `ref`로 검증함.
3. **`Music` 버스트 호출 레이트 리밋 확인**: `tizen-action` 실행 시 `0.4s` 간격 연속 호출에서 `EXECUTE_RATE_LIMITED`가 발생함을 확인하고, `1.1s` 간격으로 전 26/26 액션을 안정적으로 검증함.
4. **`Video` 타임스탬프 레이아웃 수정**: `time_row`에 `SetRequestedWidth(MATCH_PARENT)`를 추가하여 재생 위치(`42:00`)와 전체 길이(`2:07:00`)가 좌우 끝으로 정렬되도록 개선함.

---

## 5. 스크린샷 (`1024x768`, `winfo -dump_screen`)

- **Broadcast**: `verification/wave3/w3_broadcast.png` (69,101 B) — 다크 Live TV 배너(`● REC`, `TIMESHIFT ON`, `CH 9-1 KBS1`, `Morning News Desk`), `Live Channels & EPG (7)` 그리드(실시간 복원된 `CH 21-1 Old Promo` 포함)
- **Music**: `verification/wave3/w3_music.png` (60,587 B) — 다크 Now Playing 히어로(`Midnight Drive`, `1:18 / 3:54`, `Liked ★`, `Shuffle`/`Repeat`), 라이브 스테이션, `Up Next Queue (3)`
- **Video**: `verification/wave3/w3_video.png` (79,379 B) — 다크 Samsung Video 플레이어(`Interstellar Echo`, `42:00 / 2:07:00`, `CC: ko`, `Speed 1.0x`), 3컬럼 미디어 그리드(9편)
- **Art**: `verification/wave3/w3_art.png` (84,343 B) — The Frame Art Store 웜 매트 프레임(`The Starry Night`), `Matching Music Prompt`, 2컬럼 `Curated Gallery (6)`
- **Camera**: `verification/wave3/w3_camera.png` (80,369 B) — 다크 뷰파인더 배지/레티클(`LIVE PREVIEW`, `MODE: Photo`, `FLASH: auto`, `ZOOM: 1x`), `Scene Analysis` 카드(`#2 Modern Living Room`), `Recent Captures` 필름스트립(`CAP-0004`)

---

## 6. 정리 상태 및 미검증 항목

- **게스트 `/tmp` 정리**: `w3_*.png`, `e2e_*.sh`, `dlog.txt` 전량 삭제 완료 (`TARGET_TMP_CLEAN`).
- **`tizen-ornn` VM 상태**: 실행 유지 (`127.0.0.1:44097`).
- **미검증 항목**:
  - 실제 물리 터치/마우스 클릭 제스처(탭 전환·재생/일시정지·셔터·즐겨찾기·채널 변경 버튼 핸들러는 코드 연결 완료, E2E는 `action-tool` 및 시각 캡처 기준).
  - `Video`/`Music` 히어로 카드의 `ProgressBar` 트랙 시각 강조(현재 `ProgressBar` 위젯은 트리에 연결·값 갱신되나 다크 배경에서 시인성이 낮음; 차기 UI 폴리시 권장).
  - `Camera` 셔터 닫힘/전원 꺼짐/모듈 분리 런타임 시뮬레이션(`camera-domain-tests` GTest로 100% 검증 완료).
  - `Broadcast`의 `deprecated` TIDL 17개 엔드포인트 직접 호출(메서드 구현 완료, `tizen-ornn`에서는 대응 Plugin `.so` 17종 전수 검증 완료).
