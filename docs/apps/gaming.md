# Gaming (`org.tizen.gaming`)

Gaming Hub, Game Bar(FPS/레이턴시/VRR), 콘솔·클라우드 게임 실행 및 구독 조회를 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.gaming` |
| **Wave / 포맷** | W4 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Dark One UI |
| **UI 앱 ID** | `org.tizen.gaming` |
| **Service 앱 ID** | `org.tizen.gaming.service` |
| **액션 수량** | FG TIDL `3` · BG TIDL `11` · Plugin `0` · AppControl `0` · `Common_View` `3` |
| **소스 경로** | `apps/gaming/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.gaming.tpk` · `packages/armv7l/org.tizen.gaming.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (Gaming Hub) | 세부 화면 — FPS 장르 필터 적용 (`Genre: fps`) |
| :---: | :---: |
| ![기본 화면 (Gaming Hub)](images/gaming.png) | ![세부 화면 — FPS 장르 필터 적용 (`Genre: fps`)](images/gaming_detail.png) |

## 3. 제공 액션 목록

### FG TIDL (3건)

- `Tv_Tizen.Action.Gaming_CloseGameBar`
- `Tv_Tizen.Action.Gaming_Launch`
- `Tv_Tizen.Action.Gaming_OpenGameBar`

### BG TIDL (11건)

- `Tv_Tizen.Action.Gaming_AddBookmark`
- `Tv_Tizen.Action.Gaming_CheckGameBarGenreEnable`
- `Tv_Tizen.Action.Gaming_GetBookmarks`
- `Tv_Tizen.Action.Gaming_GetConnectedConsoles`
- `Tv_Tizen.Action.Gaming_GetGameBarGenre`
- `Tv_Tizen.Action.Gaming_GetGameBarGenreOptions`
- `Tv_Tizen.Action.Gaming_GetLastPlayed`
- `Tv_Tizen.Action.Gaming_GetRecentlyPlayed`
- `Tv_Tizen.Action.Gaming_GetSubscriptions`
- `Tv_Tizen.Action.Gaming_RemoveBookmark`
- `Tv_Tizen.Action.Gaming_SetGameBarGenre`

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
sdb -s <serial> install packages/x86_64/org.tizen.gaming.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.gaming"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool get-action --json Tv_Tizen.Action.Gaming_AddBookmark"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.gaming\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/gaming/tests/gaming_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
