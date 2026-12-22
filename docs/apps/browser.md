# Browser (`org.tizen.browser`)

Samsung Internet 탭 스트립, 주소창, 미디어 바, 북마크 및 방문 기록 액션을 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.browser` |
| **Wave / 포맷** | W4 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Light One UI |
| **UI 앱 ID** | `org.tizen.browser` |
| **Service 앱 ID** | `org.tizen.browser.service` |
| **액션 수량** | FG TIDL `12` · BG TIDL `1` · Plugin `0` · AppControl `0` · `Common_View` `3` |
| **소스 경로** | `apps/browser/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.browser.tpk` · `packages/armv7l/org.tizen.browser.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (Samsung Internet) | 세부 화면 — 새 탭 추가 후 (`Button: + Tab`) |
| :---: | :---: |
| ![기본 화면 (Samsung Internet)](images/browser.png) | ![세부 화면 — 새 탭 추가 후 (`Button: + Tab`)](images/browser_detail.png) |

## 3. 제공 액션 목록

### FG TIDL (12건)

- `Tv_Tizen.Action.Browser_ControlMedia`
- `Tv_Tizen.Action.Browser_ControlTab`
- `Tv_Tizen.Action.Browser_Exit`
- `Tv_Tizen.Action.Browser_GetCurrentPage`
- `Tv_Tizen.Action.Browser_GetMedia`
- `Tv_Tizen.Action.Browser_GetTabs`
- `Tv_Tizen.Action.Browser_GoToScreen`
- `Tv_Tizen.Action.Browser_Navigate`
- `Tv_Tizen.Action.Browser_OpenPage`
- `Tv_Tizen.Action.Browser_Search`
- `Tv_Tizen.Action.Browser_SetScreenOption`
- `Tv_Tizen.Action.Browser_UpdatePageList`

### BG TIDL (1건)

- `Tv_Tizen.Action.Browser_SearchPageList`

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
sdb -s <serial> install packages/x86_64/org.tizen.browser.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.browser"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool get-action --json Tv_Tizen.Action.Browser_SearchPageList"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.browser\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/browser/tests/browser_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
