# Broadcast (`org.tizen.broadcast`)

Live TV 채널 튜닝, EPG 편성표, PVR 녹화/예약, 선호 채널 관리 및 17개 방송 플러그인을 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.broadcast` |
| **Wave / 포맷** | W3 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Dark One UI |
| **UI 앱 ID** | `org.tizen.broadcast` |
| **Service 앱 ID** | `org.tizen.broadcast.service` |
| **액션 수량** | FG TIDL `13` · BG TIDL `18` · Plugin `17` · AppControl `0` · `Common_View` `3` |
| **소스 경로** | `apps/broadcast/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.broadcast.tpk` · `packages/armv7l/org.tizen.broadcast.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (Live TV / EPG) | 세부 화면 — 선호 채널 탭 (`Tab: Favorites`) |
| :---: | :---: |
| ![기본 화면 (Live TV / EPG)](images/broadcast.png) | ![세부 화면 — 선호 채널 탭 (`Tab: Favorites`)](images/broadcast_detail.png) |

## 3. 제공 액션 목록

### FG TIDL (13건)

- `Tv_Tizen.Action.Broadcast_ControlPvr`
- `Tv_Tizen.Action.Broadcast_GetCurrentChannel`
- `Tv_Tizen.Action.Broadcast_GetCurrentProgram`
- `Tv_Tizen.Action.Broadcast_LowerChannel`
- `Tv_Tizen.Action.Broadcast_PlayPvrRecording`
- `Tv_Tizen.Action.Broadcast_RaiseChannel`
- `Tv_Tizen.Action.Broadcast_SetSource`
- `Tv_Tizen.Action.Broadcast_StartPvrRecording`
- `Tv_Tizen.Action.Broadcast_StartPvrTimeshift`
- `Tv_Tizen.Action.Broadcast_StopPvrRecording`
- `Tv_Tizen.Action.Broadcast_StopPvrTimeshift`
- `Tv_Tizen.Action.Broadcast_TuneChannel`
- `Tv_Tizen.Action.Broadcast_TunePreviousChannel`

### BG TIDL (18건)

- `Tv_Tizen.Action.Broadcast_AddChannelToFavoriteList`
- `Tv_Tizen.Action.Broadcast_AddReservation`
- `Tv_Tizen.Action.Broadcast_CancelReservation`
- `Tv_Tizen.Action.Broadcast_CheckChannelInFavoriteList`
- `Tv_Tizen.Action.Broadcast_DeleteChannels`
- `Tv_Tizen.Action.Broadcast_DeletePvrRecording`
- `Tv_Tizen.Action.Broadcast_GetChannelsFromFavoriteList`
- `Tv_Tizen.Action.Broadcast_GetCurrentSourceInfo`
- `Tv_Tizen.Action.Broadcast_GetDeletedChannels`
- `Tv_Tizen.Action.Broadcast_GetFavoriteLists`
- `Tv_Tizen.Action.Broadcast_GetPrograms`
- `Tv_Tizen.Action.Broadcast_GetPvrRecordings`
- `Tv_Tizen.Action.Broadcast_GetReservations`
- `Tv_Tizen.Action.Broadcast_GetSourceInfo`
- `Tv_Tizen.Action.Broadcast_RemoveChannelFromFavoriteList`
- `Tv_Tizen.Action.Broadcast_RestoreAllDeletedChannels`
- `Tv_Tizen.Action.Broadcast_RestoreDeletedChannels`
- `Tv_Tizen.Action.Broadcast_SearchChannels`

### Plugin 액션 (17건)

| 액션 이름 | `operation` | `.so` | 주요 입력 | 설명 |
| :--- | :---: | :--- | :--- | :--- |
| `Tv_Tizen.Action.Plugin.Broadcast_AddChannelToFavoriteList` | `—` | `libchannel-provider-action.so` | `Channel`, `FavoriteList` | Idempotently add a Broadcast channel to one of five favorite lists through Managed TVS and return Status. |
| `Tv_Tizen.Action.Plugin.Broadcast_AddReservation` | `—` | `libchannel-provider-action.so` | `Channel`, `Program`, `StartTime`, `EndTime` … | Create a one-time viewing or recording reservation for a future Broadcast Program or for a Channel at a speci… |
| `Tv_Tizen.Action.Plugin.Broadcast_CancelReservation` | `—` | `libchannel-provider-action.so` | `Id`, `Channel`, `Program`, `StartTime` … | Cancel a scheduled Broadcast viewing or recording reservation. A recording that is starting or already active… |
| `Tv_Tizen.Action.Plugin.Broadcast_CheckChannelInFavoriteList` | `—` | `libchannel-provider-action.so` | `Channel`, `FavoriteList` | Return the optional FavoriteList when a Broadcast channel belongs to it, using the official direct Plugin Act… |
| `Tv_Tizen.Action.Plugin.Broadcast_DeleteChannels` | `—` | `libchannel-provider-action.so` | `channels` | Delete supplied channels only when a verified runtime TV-mode, service, and operator capability with an appro… |
| `Tv_Tizen.Action.Plugin.Broadcast_DeletePvrRecording` | `—` | `libchannel-provider-action.so` | `Path`, `ChannelName`, `ProgramName`, `Size` … | Delete a saved PVR recording. |
| `Tv_Tizen.Action.Plugin.Broadcast_GetChannelsFromFavoriteList` | `—` | `libchannel-provider-action.so` | `FavoriteList` | Return Channel[*] assigned to a favorite list through Managed TVS. |
| `Tv_Tizen.Action.Plugin.Broadcast_GetDeletedChannels` | `—` | `libchannel-provider-action.so` | — | Read retained deleted RF channels in the active TV mode and its related TV Plus channels, not other configure… |
| `Tv_Tizen.Action.Plugin.Broadcast_GetFavoriteLists` | `—` | `libchannel-provider-action.so` | — | Return FavoriteList[*] for all five current favorite lists. |
| `Tv_Tizen.Action.Plugin.Broadcast_GetPrograms` | `—` | `libchannel-provider-action.so` | `Channel`, `From`, `To`, `Limit` | Lists EPG Programs airing in a time window on one channel of the current tuner, by StartTime; defaults: tuned… |
| `Tv_Tizen.Action.Plugin.Broadcast_GetPvrRecordings` | `—` | `libchannel-provider-action.so` | — | List saved PVR recordings from the platform catalog. |
| `Tv_Tizen.Action.Plugin.Broadcast_GetReservations` | `—` | `libchannel-provider-action.so` | — | Return scheduled Broadcast viewing and recording reservations, excluding active recordings. |
| `Tv_Tizen.Action.Plugin.Broadcast_PlayPvrRecording` | `—` | `libchannel-provider-action.so` | `Path`, `ChannelName`, `ProgramName`, `Size` … | Play a saved PVR recording. |
| `Tv_Tizen.Action.Plugin.Broadcast_RemoveChannelFromFavoriteList` | `—` | `libchannel-provider-action.so` | `Channel`, `FavoriteList` | Idempotently remove a Broadcast channel from one of five favorite lists through Managed TVS and return Status. |
| `Tv_Tizen.Action.Plugin.Broadcast_RestoreAllDeletedChannels` | `—` | `libchannel-provider-action.so` | — | Restore retained active-scope RF by exact IDs and the complete TV Plus bulk scope (all profiles; related ante… |
| `Tv_Tizen.Action.Plugin.Broadcast_RestoreDeletedChannels` | `—` | `libchannel-provider-action.so` | `channels` | Selectively restore validated retained deleted RF services in the active TV mode through public TVS RestoreSe… |
| `Tv_Tizen.Action.Plugin.Broadcast_SearchChannels` | `—` | `libchannel-provider-action.so` | `Name`, `Major`, `Minor`, `Limit` | Finds every channel whose name contains what the user said (KBS: KBS1, KBS2) or that has a given channel numb… |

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
sdb -s <serial> install packages/x86_64/org.tizen.broadcast.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.broadcast"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool execute --json '{\"id\": 1, \"params\": {\"name\": \"Tv_Tizen.Action.Plugin.Broadcast_AddChannelToFavoriteList\", \"arguments\": {\"Channel\": \"<value>\"}}}'"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.broadcast\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/broadcast/tests/broadcast_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
