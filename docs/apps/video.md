# Video (`org.tizen.video`)

비디오 플레이어, 시리즈/시청목록 제어 및 통합 콘텐츠 검색·재생 플러그인 4종을 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.video` |
| **Wave / 포맷** | W3 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Dark One UI |
| **UI 앱 ID** | `org.tizen.video` |
| **Service 앱 ID** | `org.tizen.video.service` |
| **액션 수량** | FG TIDL `7` · BG TIDL `8` · Plugin `4` · AppControl `0` · `Common_View` `3` |
| **소스 경로** | `apps/video/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.video.tpk` · `packages/armv7l/org.tizen.video.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (비디오 홈) | 세부 화면 — 시리즈 탭 (`Tab: Series`) |
| :---: | :---: |
| ![기본 화면 (비디오 홈)](images/video.png) | ![세부 화면 — 시리즈 탭 (`Tab: Series`)](images/video_detail.png) |

## 3. 제공 액션 목록

### FG TIDL (7건)

- `Tv_Tizen.Action.Video_Control`
- `Tv_Tizen.Action.Video_GetCurrent`
- `Tv_Tizen.Action.Video_Play`
- `Tv_Tizen.Action.Video_PlayFile`
- `Tv_Tizen.Action.Video_SearchAndPlay`
- `Tv_Tizen.Action.Video_SetState`
- `Tv_Tizen.Action.Video_SetSubtitle`

### BG TIDL (8건)

- `Tv_Tizen.Action.Video_AddToWatchlist`
- `Tv_Tizen.Action.Video_GetDetails`
- `Tv_Tizen.Action.Video_GetSeriesEpisodes`
- `Tv_Tizen.Action.Video_GetWatchlist`
- `Tv_Tizen.Action.Video_RemoveFromWatchlist`
- `Tv_Tizen.Action.Video_Search`
- `Tv_Tizen.Action.Video_SearchContent`
- `Tv_Tizen.Action.Video_SearchSeries`

### Plugin 액션 (4건)

| 액션 이름 | `operation` | `.so` | 주요 입력 | 설명 |
| :--- | :---: | :--- | :--- | :--- |
| `Tv_Tizen.Action.Plugin.Content_Find` | `—` | `libplugin-action-tv-content.so` | `query`, `genre`, `cast`, `director` … | Search watchable TV content across live channels, TV Plus, streaming VOD catalogs, movies, dramas, and YouTub… |
| `Tv_Tizen.Action.Plugin.Content_ListPrograms` | `—` | `libplugin-action-tv-content.so` | `channel`, `utc_start_time`, `duration_seconds` | List upcoming broadcast guide (EPG) programs on one live TV channel given a plain channel number or name stri… |
| `Tv_Tizen.Action.Plugin.Content_Play` | `—` | `libplugin-action-tv-content.so` | `target` | Play watchable TV content, streaming VOD, movies, shows, or YouTube videos using an opaque target from Conten… |
| `Tv_Tizen.Action.Plugin.Media_PlayVideo` | `—` | `libplugin-action-tv-media.so` | `filePath` | Play a local video file from an absolute filesystem or USB path (such as /media/...) on the TV video player;… |

### `Common_View` (3건)

UI 트리의 주석(`AnnotatedView`)과 포커스 상태를 조회하는 공통 액션입니다.

- `Common_Tizen.Action.View_FindById`
- `Common_Tizen.Action.View_GetAnnotatedViews`
- `Common_Tizen.Action.View_GetFocusedView`

## 4. 선언된 Tizen 권한

- `http://tizen.org/privilege/appmanager.launch`
- `http://tizen.org/privilege/datasharing`

## 5. 설치 및 실행 예시

```bash
# 패키지 설치 (x86_64 에뮬레이터 기준)
sdb -s <serial> install packages/x86_64/org.tizen.video.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.video"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool execute --json '{\"id\": 1, \"params\": {\"name\": \"Tv_Tizen.Action.Plugin.Content_Find\", \"arguments\": {\"query\": \"<value>\"}}}'"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.video\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/video/tests/video_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
