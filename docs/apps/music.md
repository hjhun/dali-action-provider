# Music (`org.tizen.music`)

음악 플레이어, 재생 대기열, 라이브러리·플레이리스트·팟캐스트 검색 및 제어를 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.music` |
| **Wave / 포맷** | W3 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Dark One UI |
| **UI 앱 ID** | `org.tizen.music` |
| **Service 앱 ID** | `org.tizen.music.service` |
| **액션 수량** | FG TIDL `4` · BG TIDL `22` · Plugin `0` · AppControl `0` · `Common_View` `3` |
| **소스 경로** | `apps/music/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.music.tpk` · `packages/armv7l/org.tizen.music.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (음악 플레이어) | 세부 화면 — 플레이리스트 탭 (`Tab: Playlists`) |
| :---: | :---: |
| ![기본 화면 (음악 플레이어)](images/music.png) | ![세부 화면 — 플레이리스트 탭 (`Tab: Playlists`)](images/music_detail.png) |

## 3. 제공 액션 목록

### FG TIDL (4건)

- `Tv_Tizen.Action.Music_Play`
- `Tv_Tizen.Action.Music_PlayFile`
- `Tv_Tizen.Action.Music_SearchAndPlay`
- `Tv_Tizen.Action.Music_StartStation`

### BG TIDL (22건)

- `Tv_Tizen.Action.Music_AddToLibrary`
- `Tv_Tizen.Action.Music_AddToPlaylist`
- `Tv_Tizen.Action.Music_AddToQueue`
- `Tv_Tizen.Action.Music_Control`
- `Tv_Tizen.Action.Music_GetCurrent`
- `Tv_Tizen.Action.Music_GetPlaylistTracks`
- `Tv_Tizen.Action.Music_GetPodcastEpisodes`
- `Tv_Tizen.Action.Music_GetQueue`
- `Tv_Tizen.Action.Music_GetRecentlyPlayed`
- `Tv_Tizen.Action.Music_RemoveFromLibrary`
- `Tv_Tizen.Action.Music_RemoveFromPlaylist`
- `Tv_Tizen.Action.Music_RemoveFromQueue`
- `Tv_Tizen.Action.Music_Search`
- `Tv_Tizen.Action.Music_SearchAlbum`
- `Tv_Tizen.Action.Music_SearchArtist`
- `Tv_Tizen.Action.Music_SearchPlaylist`
- `Tv_Tizen.Action.Music_SearchPodcast`
- `Tv_Tizen.Action.Music_SearchPodcastEpisode`
- `Tv_Tizen.Action.Music_SearchStation`
- `Tv_Tizen.Action.Music_SearchTrack`
- `Tv_Tizen.Action.Music_SetAffinity`
- `Tv_Tizen.Action.Music_SetState`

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
sdb -s <serial> install packages/x86_64/org.tizen.music.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.music"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool get-action --json Tv_Tizen.Action.Music_AddToLibrary"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.music\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/music/tests/music_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
