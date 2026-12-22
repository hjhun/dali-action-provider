# Camera (`org.tizen.camera`)

뷰파인더, 사진 촬영, AI 화면 분석 및 카메라 상태 조회를 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.camera` |
| **Wave / 포맷** | W3 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Dark One UI |
| **UI 앱 ID** | `org.tizen.camera` |
| **Service 앱 ID** | `org.tizen.camera.service` |
| **액션 수량** | FG TIDL `2` · BG TIDL `1` · Plugin `0` · AppControl `0` · `Common_View` `3` |
| **소스 경로** | `apps/camera/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.camera.tpk` · `packages/armv7l/org.tizen.camera.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (뷰파인더 1x) | 세부 화면 — 2x 줌 적용 상태 (`Button: 2x Zoom`) |
| :---: | :---: |
| ![기본 화면 (뷰파인더 1x)](images/camera.png) | ![세부 화면 — 2x 줌 적용 상태 (`Button: 2x Zoom`)](images/camera_detail.png) |

## 3. 제공 액션 목록

### FG TIDL (2건)

- `Tv_Tizen.Action.Camera_AnalyzeView`
- `Tv_Tizen.Action.Camera_TakePhoto`

### BG TIDL (1건)

- `Tv_Tizen.Action.Camera_GetStatus`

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
sdb -s <serial> install packages/x86_64/org.tizen.camera.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.camera"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool get-action --json Tv_Tizen.Action.Camera_GetStatus"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.camera\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/camera/tests/camera_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
