# MultiView (`org.tizen.multiview`)

Split/PIP 화면 분할 프리뷰, 사운드 포커스 및 풀스크린 전환을 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.multiview` |
| **Wave / 포맷** | W4 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Dark One UI |
| **UI 앱 ID** | `org.tizen.multiview` |
| **Service 앱 ID** | `org.tizen.multiview.service` |
| **액션 수량** | FG TIDL `11` · BG TIDL `3` · Plugin `0` · AppControl `0` · `Common_View` `3` |
| **소스 경로** | `apps/multiview/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.multiview.tpk` · `packages/armv7l/org.tizen.multiview.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (MultiView 기본) | 세부 화면 — 2분할 레이아웃 적용 (`Layout: Split 2`) |
| :---: | :---: |
| ![기본 화면 (MultiView 기본)](images/multiview.png) | ![세부 화면 — 2분할 레이아웃 적용 (`Layout: Split 2`)](images/multiview_detail.png) |

## 3. 제공 액션 목록

### FG TIDL (11건)

- `Tv_Tizen.Action.MultiView_AddApp`
- `Tv_Tizen.Action.MultiView_Close`
- `Tv_Tizen.Action.MultiView_Launch`
- `Tv_Tizen.Action.MultiView_LaunchSplit`
- `Tv_Tizen.Action.MultiView_OpenPip`
- `Tv_Tizen.Action.MultiView_RemoveApp`
- `Tv_Tizen.Action.MultiView_SetFocus`
- `Tv_Tizen.Action.MultiView_SetFullscreen`
- `Tv_Tizen.Action.MultiView_SetPipPosition`
- `Tv_Tizen.Action.MultiView_SetScreenSize`
- `Tv_Tizen.Action.MultiView_SwapPip`

### BG TIDL (3건)

- `Tv_Tizen.Action.MultiView_GetModeInfo`
- `Tv_Tizen.Action.MultiView_GetRunningApps`
- `Tv_Tizen.Action.MultiView_GetSupportedApps`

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
sdb -s <serial> install packages/x86_64/org.tizen.multiview.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.multiview"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool get-action --json Tv_Tizen.Action.MultiView_GetModeInfo"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.multiview\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/multiview/tests/multiview_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
