# Art (`org.tizen.art`)

The Frame 아트 스토어 작품 표시, 즐겨찾기, 커스텀 전시 및 아트 검색 플러그인을 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.art` |
| **Wave / 포맷** | W3 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Light One UI |
| **UI 앱 ID** | `org.tizen.art` |
| **Service 앱 ID** | `org.tizen.art.service` |
| **액션 수량** | FG TIDL `3` · BG TIDL `3` · Plugin `1` · AppControl `0` · `Common_View` `3` |
| **소스 경로** | `apps/art/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.art.tpk` · `packages/armv7l/org.tizen.art.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (아트 스토어) | 세부 화면 — 즐겨찾기 작품 탭 (`Tab: Favorites`) |
| :---: | :---: |
| ![기본 화면 (아트 스토어)](images/art.png) | ![세부 화면 — 즐겨찾기 작품 탭 (`Tab: Favorites`)](images/art_detail.png) |

## 3. 제공 액션 목록

### FG TIDL (3건)

- `Tv_Tizen.Action.Art_GetCurrent`
- `Tv_Tizen.Action.Art_Show`
- `Tv_Tizen.Action.Art_ShowCustom`

### BG TIDL (3건)

- `Tv_Tizen.Action.Art_AddToFavorites`
- `Tv_Tizen.Action.Art_GetFavorites`
- `Tv_Tizen.Action.Art_RemoveFromFavorites`

### Plugin 액션 (1건)

| 액션 이름 | `operation` | `.so` | 주요 입력 | 설명 |
| :--- | :---: | :--- | :--- | :--- |
| `Tv_Tizen.Action.Plugin.Art_Search` | `—` | `libplugin-action-tv-art.so` | `query`, `limit` | Search Art Mode artworks by title, artist, or tag; pass a returned Artwork to Tv_Tizen.Action.Art_Show to dis… |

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
sdb -s <serial> install packages/x86_64/org.tizen.art.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.art"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool execute --json '{\"id\": 1, \"params\": {\"name\": \"Tv_Tizen.Action.Plugin.Art_Search\", \"arguments\": {\"query\": \"<value>\"}}}'"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.art\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/art/tests/art_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
